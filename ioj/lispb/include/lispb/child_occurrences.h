#pragma once
#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/s7_field_options.h>
#include <lispb/schema_initializer.h>
#include <lispb/type_expressions.h>

#include <cstdint>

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
    TypeExpressions<Indexing> enum_accessor;
    Column<SchemaInitializer> initializer;
    Column<S7FieldOptions> s7;
};

}
