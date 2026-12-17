#include "soa_body.h"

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
#include <stdexcept>
#include <string>
#include <string_view>

namespace lispb::cpp::detail {

void validate_soa_body_columns(schema::TypeGraph const& graph,
                               ModuleHandle module,
                               DeclarationHandle schema,
                               std::string_view const body) {
    auto const& decls{graph.declarations()};
    scan_soa_columns(
        body,
        decls.strings().view(decls.soas.name[schema]),
        [&](std::size_t, std::size_t, std::span<std::string const> const path) {
            auto current{schema};
            auto current_module{module};
            auto const count{path.size()};
            for (std::size_t index{}; index < count; ++index) {
                auto const members{decls.items(decls.soas.members[current])};
                auto const found{std::ranges::find(members, path[index], [&](auto id) {
                    return decls.strings().view(decls.soa_members.name[id]);
                })};
                if (found == members.end()) {
                    throw std::invalid_argument{
                        std::format("SOA '{}' has no column '{}'",
                                    std::string{decls.strings().view(decls.soas.name[current])},
                                    path[index])};
                }
                auto const member{*found};
                if (index + 1 < count) {
                    current = graph.nested_table(
                        graph.resolved(current_module, decls.soa_members.type[member]));
                    if (!current.value) {
                        throw std::invalid_argument{std::format(
                            "Table column path requires a nested column: {}", path[index])};
                    }
                    current_module = graph.declaration_module(current);
                }
            }
        });
}

}
