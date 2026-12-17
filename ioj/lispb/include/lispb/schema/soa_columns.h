#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <limits>

namespace lispb {

struct SoaColumns {
    using Index = ZeroBasedIndex<SoaColumnId, std::numeric_limits<std::uint32_t>::max()>;

    [[nodiscard]] auto append() -> SoaColumnId;

    IndexedColumn<TypeRefId, Index> semantic_type;
    IndexedColumn<TypeRefId, Index> relationship;
};

} // namespace lispb
