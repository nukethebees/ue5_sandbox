#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct TaggedUnionSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::tagged_union>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> TypeId;

    Column<StringId> name;
    Column<TypeId> tag_enum;
    Column<TypeRefId> tag_type;
    ListColumn<ChildOccurrenceId, Indexing> cases;
    Column<std::optional<std::uint32_t>> bits;
    Column<StringId> export_specifier;
};

}
