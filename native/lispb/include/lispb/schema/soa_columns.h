#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <limits>

namespace lispb::schema {

struct SoaColumns {
    using Index = ZeroBasedIndex<SoaColumnId, std::numeric_limits<std::uint32_t>::max()>;

    [[nodiscard]] auto append() -> SoaColumnId;
    [[nodiscard]] auto index(SoaColumnId id) const -> std::uint32_t;

    IndexedColumn<ResolvedOccurrenceId, Index> semantic_type;
    IndexedColumn<ResolvedOccurrenceId, Index> relationship;
};

} // namespace lispb::schema
