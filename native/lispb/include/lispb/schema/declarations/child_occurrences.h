#pragma once
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/child_occurrence_kind.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/s7_field_options.h>
#include <lispb/schema/declarations/schema_initializer.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

enum class MemberVisibility : std::uint8_t { named, inline_members };

struct EnumAccessorKey {
    TypeRefId enumeration;
    StringId enumerator;
};

struct ChildOccurrences {
    using Indexing = OneBasedIndex<ChildOccurrenceId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ChildOccurrenceId;
    [[nodiscard]] auto index(ChildOccurrenceId id) const -> std::uint32_t;
    void clear();

    Column<ChildOccurrenceKind> kind;
    Column<MemberVisibility> member_visibility;
    Column<StringId> name;
    Column<TypeRefId> type;
    Column<std::optional<std::uint64_t>> count;
    Column<std::optional<std::uint32_t>> bits;
    Column<std::optional<StringId>> case_label;
    Column<std::optional<EnumAccessorKey>> enum_accessor;
    Column<std::optional<StringId>> tag;
    Column<std::optional<SemanticRelationId>> relationship;
    Column<std::optional<SchemaInitializer>> initializer;
    Column<S7FieldOptions> s7;
    Column<std::optional<PackedIntegerValue>> default_value;
};

}
