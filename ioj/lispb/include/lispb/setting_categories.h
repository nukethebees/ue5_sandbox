#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/semantic_indices.h>

namespace lispb {

struct SettingCategories {
    using Indexing = OneBasedIndex<SettingCategoryId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SettingCategoryId;

    Column<StringId> name;
    Column<StringId> label;
};

}
