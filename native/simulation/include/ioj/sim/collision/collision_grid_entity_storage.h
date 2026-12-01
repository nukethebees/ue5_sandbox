#pragma once

#include "ioj/sim/collision/collision_grid.h"
#include "ioj/sim/collision/collision_types.h"
#include "ioj/sim/collision/entity_cell_data.h"
#include "ioj/sim/collision/world_aabbs.h"
#include "ioj/sim/entities/entity_id.h"
#include <ioj/enum_array.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim::collision {
struct CollisionGridEntityStorage {
    using CellEntryOffset = std::uint32_t;
    using CellEntryCount = std::uint16_t;

    explicit CollisionGridEntityStorage(std::pmr::memory_resource& memory)
        : cell_offsets{&memory}
        , cell_counts{&memory}
        , non_empty_cell_indices{&memory}
        , entities{&memory}
        , aabbs{memory}
        , cell_write_indices{&memory}
        , rebuild_entity_data{memory}
        , entity_row_to_aabb_row{make_enum_array<EntityType>(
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
    // Map each per-type entity-storage row to its cached world-space AABB row.
    // Rows omitted from the rebuild have invalid_entity_aabb_row.
    EnumArray<std::pmr::vector<EntityAabbRow>, EntityType> entity_row_to_aabb_row;
};
} // namespace ioj::sim::collision
