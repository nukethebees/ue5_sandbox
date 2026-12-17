#include "soa_body.h"

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::detail {

auto resolve_soa_body(Diagnostics& diagnostics,
                      schema::TypeGraph const& graph,
                      ModuleHandle module,
                      DeclarationHandle schema,
                      FunctionSchemaId function,
                      schema::SoaBody& result) -> DiagnosticId {
    auto const& decls{graph.declarations()};
    auto const schema_name{decls.strings().view(decls.soas.name[schema])};
    bool first{true};
    for (auto const line : decls.items(decls.functions.body_lines[function])) {
        if (!first) {
            result.text += '\n';
        }
        first = false;
        auto const offset{result.text.size()};
        auto const body{decls.strings().view(line)};
        result.text += body;
        constexpr std::string_view marker{"$column("};
        std::size_t begin{};
        std::vector<std::string> path;
        while ((begin = body.find(marker, begin)) != std::string::npos) {
            auto const end{body.find(')', begin + marker.size())};
            if (end == std::string::npos) {
                return diagnostics.add<DiagnosticKind::unterminated_column_reference_in_soa>(
                    {}, schema_name);
            }
            path.clear();
            auto part{begin + marker.size()};
            while (part <= end) {
                auto const separator{std::min(body.find('.', part), end)};
                auto const name{body.substr(part, separator - part)};
                if (name.empty() ||
                    name.find_first_not_of(
                        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789-") !=
                        std::string::npos) {
                    return diagnostics.add<DiagnosticKind::invalid_column_path_in_soa>({},
                                                                                       schema_name);
                }
                path.emplace_back(name);
                std::ranges::replace(path.back(), '-', '_');
                part = separator + 1;
            }
            schema::ColumnReference column{offset + begin, offset + end + 1, {}};
            auto current{schema};
            auto current_module{module};
            auto const count{path.size()};
            for (std::size_t index{}; index < count; ++index) {
                auto const members{decls.items(decls.soas.members[current])};
                auto const found{std::ranges::find(members, path[index], [&](auto id) {
                    return decls.strings().view(decls.soa_members.name[id]);
                })};
                if (found == members.end()) {
                    return diagnostics.add<DiagnosticKind::soa_has_no_column>(
                        {},
                        std::string{decls.strings().view(decls.soas.name[current])},
                        path[index]);
                }
                auto const member{*found};
                column.path.push_back(decls.soa_members.name[member]);
                if (index + 1 < count) {
                    current = graph.nested_table(
                        graph.resolved(current_module, decls.soa_members.type[member]));
                    if (!current.value) {
                        return diagnostics
                            .add<DiagnosticKind::table_column_path_requires_a_nested_column>(
                                {}, path[index]);
                    }
                    current_module = graph.declaration_module(current);
                }
            }
            result.columns.push_back(std::move(column));
            begin = end + 1;
        }
    }
    return {};
}

}
