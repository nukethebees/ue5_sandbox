#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_operator.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct IntegerScalarSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::integer_scalar>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<std::uint8_t> signedness;
    Column<PackedIntegerValue> minimum_value;
    Column<PackedIntegerValue> maximum_value;
    Column<std::optional<std::uint32_t>> bit_width;
    Column<SchemaRange<PackedNamedCodeId>> named_codes;
    Column<SchemaRange<IntegerScalarOperator>> operators;
    Column<std::optional<SemanticRelationId>> relationship;
};

}
