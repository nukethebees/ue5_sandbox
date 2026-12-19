#pragma once

#include <ioj/index_span.h>

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>

#include <span>
#include <vector>

namespace lispb {

struct TaggedUnions {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::tagged_union>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    auto cases(TypeId id) const -> std::span<TypeId const> {
        auto const range{case_ranges[id]};
        return std::span{case_types}.subspan(range.offset, range.count);
    }

    Column<TypeId> tags;
    Column<ioj::IndexSpan> case_ranges;
    std::vector<TypeId> case_types;
};

}
