#pragma once

#include "ioj/sim/collision/collision_grid.h"
#include "ioj/sim/collision/collision_types.h"
#include "ioj/sim/collision/entity_cell_data.h"
#include "ioj/sim/collision/world_aabbs.h"
#include "ioj/sim/entities/entity_id.h"
#include <ioj/enum_array.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim::collision {
struct CollisionGridEntityStorage {
    using CellEntryOffset = std::uint32_t;
    using CellEntryCount = std::uint16_t;

    CollisionGridEntityStorage(std::size_t const cell_count, std::pmr::memory_resource& memory)
        : cell_offsets{cell_count, &memory}
        , cell_counts{cell_count, &memory}
        , non_empty_cell_indices{&memory}
        , entities{&memory}
        , aabbs{memory}
        , cell_write_indices{cell_count, &memory}
        , rebuild_entity_data{memory}
        , bounds_by_id{make_enum_array<EntityType>(
              [&memory] { return std::pmr::vector<EntityAabbRow>{&memory}; })} {}

    /* **************************************** */
    // Grid contents
    /* **************************************** */
    std::pmr::vector<CellEntryOffset> cell_offsets;
    std::pmr::vector<CellEntryCount> cell_counts;
    std::pmr::vector<CellIndex> non_empty_cell_indices;
    std::pmr::vector<EntityId> entities;
    WorldAABBs aabbs;

    /* **************************************** */
    // Rebuild scratch
    /* **************************************** */
    std::pmr::vector<CellEntryOffset> cell_write_indices;
    EntityCellData rebuild_entity_data;
    EnumArray<std::pmr::vector<EntityAabbRow>, EntityType> bounds_by_id;
};
} // namespace ioj::sim::collision
