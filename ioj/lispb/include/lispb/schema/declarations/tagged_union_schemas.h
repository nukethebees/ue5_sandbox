#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct TaggedUnionSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, LanguageKeyword::tagged_union>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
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
