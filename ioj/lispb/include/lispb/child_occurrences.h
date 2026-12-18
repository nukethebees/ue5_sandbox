#pragma once
#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/packed_integer_value.h>
#include <lispb/s7_field_options.h>
#include <lispb/schema_initializer.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <optional>

namespace lispb {

enum class MemberVisibility : std::uint8_t { named, inline_members };

struct ChildOccurrences {
    using Indexing = OneBasedIndex<ResolvedChildId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ResolvedChildId;

    Column<MemberVisibility> member_visibility;
    Column<StringId> name;
    TypeExpressions<Indexing> type;
    Column<std::optional<std::uint64_t>> count;
    TypeExpressions<Indexing> enum_accessor;
    Column<std::optional<SemanticRelationId>> relationship;
    Column<SchemaInitializer> initializer;
    Column<S7FieldOptions> s7;
    Column<std::optional<PackedIntegerValue>> packed_default;
};

}
