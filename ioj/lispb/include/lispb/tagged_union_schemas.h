#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct TaggedUnionSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::tagged_union>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    Column<ResolvedChildId> tag;
    ListColumn<ResolvedChildId, Indexing> cases;
    Column<std::optional<std::uint32_t>> bits;
    Column<StringId> export_specifier;
};

}
