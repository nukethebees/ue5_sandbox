#include "packed_value_internal.h"

#include <lispb/fixed_width_integer_types.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/resolved_occurrences.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <optional>
#include <string_view>

namespace lispb::codegen::detail {

auto packed_unsigned_width(std::string_view const spelling) -> std::optional<int> {
    for (auto const& entry : fixed_width_integer_types) {
        if (!entry.type.is_signed() && (spelling == entry.name || spelling == entry.native_name)) {
            return bit_count(entry.type.width());
        }
    }
    return std::nullopt;
}
auto packed_signed_width(std::string_view const spelling) -> std::optional<int> {
    for (auto const& entry : fixed_width_integer_types) {
        if (entry.type.is_signed() && (spelling == entry.name || spelling == entry.native_name)) {
            return bit_count(entry.type.width());
        }
    }
    return std::nullopt;
}

auto find_integer_domain(TypeRefId const reference,
                         lispb::schema::TypeGraph const& graph,
                         ModuleHandle const module) -> std::optional<schema::TypeDefinitionId> {
    auto const& decls{graph.declarations()};
    auto const& references{decls.type_refs};
    auto const row{references.index(reference)};
    if (!decls.strings().view(references.suffix[row]).empty() || references.nested[row]) {
        return std::nullopt;
    }
    auto const occurrence{graph.resolved(module, reference)};
    auto const& occurrences{graph.occurrences()};
    return schema::integer_domain(graph, occurrences.type[occurrences.index(occurrence)]);
}

}
