#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>

namespace lispb {

struct SettingCategorySchemas {
    using Indexing = OneBasedIndex<SettingCategoryId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SettingCategoryId;

    Column<StringId> name;
    Column<StringId> label;
};

}
