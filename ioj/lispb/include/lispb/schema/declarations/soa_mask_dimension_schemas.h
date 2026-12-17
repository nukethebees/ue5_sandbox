#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>

namespace lispb {

struct SoaMaskDimensionSchemas {
    using Indexing = OneBasedIndex<SoaMaskDimensionId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SoaMaskDimensionId;

    Column<StringId> index_name;
    Column<StringId> extent;
};

}
