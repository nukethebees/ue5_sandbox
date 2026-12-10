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
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;

    IndexedColumn<std::uint8_t, Index> signedness;
    IndexedColumn<codegen::PackedIntegerValue, Index> minimum_value;
    IndexedColumn<codegen::PackedIntegerValue, Index> maximum_value;
    IndexedColumn<std::uint32_t, Index> bit_width;
    IndexedColumn<codegen::SchemaRange<codegen::PackedNamedCodeId>, Index> named_codes;
    IndexedColumn<ResolvedOccurrenceId, Index> relationship;
    IndexedColumn<ResolvedOccurrenceId, Index> cpp_representation;
};

} // namespace lispb::schema
