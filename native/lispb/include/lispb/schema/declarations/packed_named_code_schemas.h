#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>

#include <cstdint>

namespace lispb::codegen {

struct PackedNamedCodeSchemas {
    using Indexing = OneBasedIndex<PackedNamedCodeId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> PackedNamedCodeId;
    [[nodiscard]] auto index(PackedNamedCodeId id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<PackedIntegerValue> value;
    Column<std::uint8_t> sentinel;
};

}
