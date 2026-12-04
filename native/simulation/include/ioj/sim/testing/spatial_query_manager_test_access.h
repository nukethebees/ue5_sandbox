#pragma once

#include <ioj/sim/collision/spatial_query_manager.h>

namespace ioj::sim {
struct SpatialQueryManagerTestAccess {
    static void bind_motion(SpatialQueryManager& manager, EntityTables const& tables) {
        manager.bind_motion(tables);
    }
    static auto uniform_grid(SpatialQueryManager& manager) noexcept
        -> collision::CollisionUniformGrid& {
        return manager.collision_system_.uniform_grid_;
    }
    static auto uniform_grid(SpatialQueryManager const& manager) noexcept
        -> collision::CollisionUniformGrid const& {
        return manager.collision_system_.uniform_grid_;
    }
};
} // namespace ioj::sim
