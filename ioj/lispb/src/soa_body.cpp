#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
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

namespace lispb {
auto SchemaAnalyzer::resolve_soa_body(TypeId schema, FunctionSchemaId function) -> DiagnosticId {
    auto const schema_name{str(graph.name(schema))};
    auto const ctx{
        std::format("SOA '{}' function '{}'", schema_name, str(graph.functions.name[function]))};
    if (auto pending{append_columns.find(function)}; pending != append_columns.end()) {
        auto& resolved{graph.functions.append_columns[function].emplace()};
        auto const& direct{graph.table(schema).direct};

        for (auto column : pending->second) {
            auto it{direct.find(column)};
            if (it == direct.end() || is_valid(graph.nested(it->second))) {
                return diagnostics
                    .add<DiagnosticKind::append_column_must_name_a_direct_array_member>(
                        {}, ctx, diagnostics.strings().view(column));
            }

            if (std::ranges::contains(resolved, it->second)) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " append columns", str(column));
            }
            resolved.push_back(it->second);
        }
    }

    std::size_t offset{};
    for (auto line : graph.functions.body_lines[function]) {
        auto const body{diagnostics.strings().view(line)};
        constexpr std::string_view marker{"$column("};
        std::size_t begin{};

        while ((begin = body.find(marker, begin)) != std::string::npos) {
            if (graph.functions.is_static[function]) {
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
                        {}, diagnostics.strings().view(graph.soas.name[current]), key);
                }

                auto const member{found->second};
                column.path.push_back(member);

                if (separator < end) {
                    current = graph.nested(member);
                    if (!is_valid(current)) {
                        return diagnostics
                            .add<DiagnosticKind::table_column_path_requires_a_nested_column>({},
                                                                                             key);
                    }
                }

                part = separator + 1;
            }

            graph.functions.columns[function].push_back(std::move(column));
            begin = end + 1;
        }
        offset += body.size() + 1;
    }

    return {};
}

}
