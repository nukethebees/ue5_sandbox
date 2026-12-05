#pragma once

#include "ioj/sim/collision/chunk_directory.h"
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
    explicit CollisionGridEntityStorage(std::pmr::memory_resource& memory)
        : directory{memory}
        , entities{&memory}
        , aabbs{memory}
        , rebuild_entity_data{memory}
        , entity_row_to_aabb_row{make_enum_array<EntityType>(
              [&memory] { return std::pmr::vector<EntityAabbRow>{&memory}; })} {}

    /* **************************************** */
    // Grid contents
    /* **************************************** */
    ChunkDirectory directory;
    std::pmr::vector<EntityId> entities;
    WorldAABBs aabbs;

    /* **************************************** */
    // Rebuild scratch
    /* **************************************** */
    EntityCellData rebuild_entity_data;
    // Map each per-type entity-storage row to its cached world-space AABB row.
    // Rows omitted from the rebuild have invalid_entity_aabb_row.
    EnumArray<std::pmr::vector<EntityAabbRow>, EntityType> entity_row_to_aabb_row;
};
} // namespace ioj::sim::collision
