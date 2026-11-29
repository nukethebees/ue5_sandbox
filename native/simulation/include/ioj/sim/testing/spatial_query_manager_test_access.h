#pragma once

#include <ioj/sim/collision/spatial_query_manager.h>

namespace ioj::sim {
struct SpatialQueryManagerTestAccess {
    static void set_motion(SpatialQueryManager& manager,
                           EntityType type,
                           vectors3f::ConstView locations,
                           vectors3f::ConstView velocities = {}) {
        manager.locations_[type] = locations;
        manager.velocities_[type] = velocities;
    }
    static void
        set_player_motion(SpatialQueryManager& manager, Vector3f location, Vector3f velocity) {
        manager.set_player_motion(location, velocity);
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
