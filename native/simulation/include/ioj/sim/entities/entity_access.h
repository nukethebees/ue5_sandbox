#pragma once

#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/player/player_spatial_data.h>

#include <cstdint>
#include <span>

namespace ioj::sim {
class EntityLedger;

inline auto contains_entity(EntityTables const& tables, EntityId player_id, EntityId id) -> bool {
    return id.is_valid() &&
           (id.entity_type() == EntityType::PlayerShip ? id == player_id : tables.contains(id));
}

inline auto entity_location(EntityTables const& tables,
                            PlayerSpatialData const& player,
                            EntityId id) -> Vector3f {
    return id.entity_type() == EntityType::PlayerShip ? player.location : tables.location(id);
}

void gather_health(EntityTables const& tables, EntityRuns const& batch, std::span<Health> output);
void gather_teams(EntityLedger const& ledger, EntityRuns const& batch, std::span<Team> output);
void gather_orientations(EntityTables const& tables,
                         PlayerSpatialData const& player,
                         EntityRuns const& batch,
                         quaternion4fs::View output);
void gather_motion(EntityTables const& tables,
                   PlayerSpatialData const& player,
                   EntityRuns const& batch,
                   vectors3f::View locations,
                   vectors3f::View velocities = {},
                   std::span<std::uint8_t> found = {});
} // namespace ioj::sim
