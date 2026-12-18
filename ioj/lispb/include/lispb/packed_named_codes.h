#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/packed_integer_value.h>

namespace lispb {

struct PackedNamedCodes {
    using Indexing = OneBasedIndex<PackedNamedCodeId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> PackedNamedCodeId;

    Column<StringId> name;
    Column<PackedIntegerValue> value;
};

}
