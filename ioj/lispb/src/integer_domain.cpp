#include <lispb/schema/integer_domain.h>

#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/external_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/type_graph.h>

#include <optional>

namespace lispb::schema {

auto integer_domain(TypeGraph const& graph, TypeId const type) -> std::optional<IntegerDomainId> {
    auto const definition{graph.definition(type)};
    auto const& definitions{graph.definitions()};
    switch (definition.kind()) {
        case TypeDefinitionKind::integer_scalar:
            return definitions.integer_scalars.domain[definition];
        case TypeDefinitionKind::external:
            return definitions.externals.integer_semantics[definitions.externals.index(definition)];
        default:
            return std::nullopt;
    }
}
}
