#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct ResolvedChildren {
    using Index = OneBasedIndex<ResolvedChildId>;

    [[nodiscard]] auto append() -> ResolvedChildId;

    IndexedColumn<ChildOccurrenceId, Index> source;
    IndexedColumn<StringId, Index> name;
    IndexedColumn<ResolvedOccurrenceId, Index> semantic_type;
    IndexedColumn<std::optional<std::uint64_t>, Index> count;
    IndexedColumn<ResolvedOccurrenceId, Index> relationship;
    IndexedColumn<std::optional<PackedIntegerValue>, Index> default_value;
};

}
