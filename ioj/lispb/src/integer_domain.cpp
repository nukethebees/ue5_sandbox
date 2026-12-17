#include <lispb/schema/integer_domain.h>

#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_graph.h>

#include <optional>

namespace lispb {

auto integer_domain(TypeGraph const& graph, TypeId const type) -> std::optional<IntegerDomainId> {
    if (type.kind() != LanguageKeyword::integer_scalar) {
        return std::nullopt;
    }

    return graph.declarations().integer_scalars.domain[type.declaration()];
}
}
