#pragma once

#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/player/player_spatial_data.h>

#include <cstdint>
#include <span>

namespace ioj::sim {
struct EntityAccess {
    EntityTables const& tables;
    PlayerSpatialData player{};

    auto contains(EntityId id) const -> bool {
        return id.is_valid() &&
               (id.entity_type() == EntityType::PlayerShip ? id == player.id : tables.contains(id));
    }
    auto team(EntityId id) const -> Team {
        return id.entity_type() == EntityType::PlayerShip ? player.team : tables.team(id);
    }
    auto health(EntityId id) const -> Health {
        return id.entity_type() == EntityType::PlayerShip ? player.health : tables.health(id);
    }
    auto velocity(EntityId id) const -> Vector3f {
        return id.entity_type() == EntityType::PlayerShip ? player.velocity : tables.velocity(id);
    }
    auto orientation(EntityId id) const -> Quaternion4f {
        return id.entity_type() == EntityType::PlayerShip ? player.orientation
                                                          : tables.orientation(id);
    }
    auto location(EntityId id) const -> Vector3f {
        return id.entity_type() == EntityType::PlayerShip ? player.location : tables.location(id);
    }

    void gather_motion(EntityRuns const& batch,
                       vectors3f::View locations,
                       vectors3f::View velocities = {},
                       std::span<std::uint8_t> found = {}) const;
};
} // namespace ioj::sim
