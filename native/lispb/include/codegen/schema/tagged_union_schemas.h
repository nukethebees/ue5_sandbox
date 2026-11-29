#pragma once

#include <codegen/schema/cpp_projection.h>
#include <codegen/schema/declaration_handle.h>
#include <codegen/schema/indices.h>
#include <codegen/schema/schema_range.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct TaggedUnionSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::tagged_union>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto clone(DeclarationHandle id) -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<DeclarationHandle> tag_enum;
    Column<TypeRefId> tag_type;
    Column<std::uint8_t> inferred_tag_name;
    Column<SchemaRange<ChildOccurrenceId>> cases;
    Column<SchemaRange<EnumeratorId>> case_values;
    Column<std::optional<std::uint32_t>> bits;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<StringId> export_specifier;
};

}
