#pragma once

#include <codegen/schema/cpp_projection.h>
#include <codegen/schema/declaration_handle.h>
#include <codegen/schema/declaration_kind.h>
#include <codegen/schema/indices.h>
#include <codegen/schema/layout_kind.h>
#include <codegen/schema/schema_range.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>

#include <optional>

namespace lispb::codegen {

struct UnionSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::union_type>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto clone(DeclarationHandle id) -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<LayoutKind> layout;
    Column<std::optional<std::uint32_t>> bits;
    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<SchemaRange<ChildOccurrenceId>> alternatives;
    Column<StringId> export_specifier;
};

}
