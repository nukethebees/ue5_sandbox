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
#include <span>
#include <string>
#include <string_view>

namespace lispb::cpp::detail {

auto validate_soa_body_columns(Diagnostics& diagnostics,
                               schema::TypeGraph const& graph,
                               ModuleHandle module,
                               DeclarationHandle schema,
                               std::string_view const body) -> DiagnosticId {
    auto const& decls{graph.declarations()};
    auto validate_column =
        [&](std::size_t, std::size_t, std::span<std::string const> const path) -> DiagnosticId {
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
                    {}, std::string{decls.strings().view(decls.soas.name[current])}, path[index]);
            }
            auto const member{*found};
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
        return {};
    };
    if (auto error{scan_soa_columns(
            diagnostics, body, decls.strings().view(decls.soas.name[schema]), validate_column)};
        error.value) {
        return error;
    }

    return {};
}

}
