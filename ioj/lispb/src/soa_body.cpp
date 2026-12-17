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
                      Declarations const& decls,
                      TypeGraph const& graph,
                      DeclarationHandle schema,
                      FunctionSchemaId function,
                      std::string_view ctx,
                      SoaBody& result) -> DiagnosticId {
    auto const schema_name{diagnostics.strings().view(decls.soas.name[schema])};

    if (auto columns{decls.functions.append_columns[function]}) {
        auto const& direct{graph.table(schema).direct};

        for (auto column : decls.items(*columns)) {
            auto it{direct.find(column)};
            if (it == direct.end() || graph.nested(it->second).value) {
                return diagnostics
                    .add<DiagnosticKind::append_column_must_name_a_direct_array_member>(
                        {}, ctx, diagnostics.strings().view(column));
            }

            result.append.push_back(it->second);
        }
    }

    bool first{true};

    for (auto const line : decls.items(decls.functions.body_lines[function])) {
        if (!first) {
            result.text += '\n';
        }

        first = false;
        auto const offset{result.text.size()};
        auto const body{diagnostics.strings().view(line)};
        result.text += body;

        constexpr std::string_view marker{"$column("};
        std::size_t begin{};

        while ((begin = body.find(marker, begin)) != std::string::npos) {
            if (decls.functions.is_static[function]) {
                return diagnostics
                    .add<DiagnosticKind::static_function_cannot_access_a_receiver_column>({}, ctx);
            }

            auto const end{body.find(')', begin + marker.size())};
            if (end == std::string::npos) {
                return diagnostics.add<DiagnosticKind::unterminated_column_reference_in_soa>(
                    {}, schema_name);
            }

            ColumnReference column{offset + begin, offset + end + 1, {}};
            auto current{schema};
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

                std::string key{name};
                std::ranges::replace(key, '-', '_');
                auto const& members{graph.table(current).direct};
                auto const found{members.find(diagnostics.strings().find(key))};
                if (found == members.end()) {
                    return diagnostics.add<DiagnosticKind::soa_has_no_column>(
                        {}, diagnostics.strings().view(decls.soas.name[current]), key);
                }

                auto const member{found->second};
                column.path.push_back(decls.soa_members.name[member]);

                if (separator < end) {
                    current = graph.nested(member);
                    if (!current.value) {
                        return diagnostics
                            .add<DiagnosticKind::table_column_path_requires_a_nested_column>({},
                                                                                             key);
                    }
                }

                part = separator + 1;
            }

            result.columns.push_back(std::move(column));
            begin = end + 1;
        }
    }

    return {};
}

}
