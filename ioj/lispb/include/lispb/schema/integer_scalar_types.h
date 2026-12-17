#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <optional>

namespace lispb::schema {

struct IntegerScalarTypes {
    using Index = TaggedIndex<TypeDefinitionId, TypeDefinitionKind::integer_scalar>;

    [[nodiscard]] auto append() -> TypeDefinitionId;

    IndexedColumn<IntegerDomainId, Index> domain;
    IndexedColumn<ResolvedOccurrenceId, Index> relationship;
};

} // namespace lispb::schema
