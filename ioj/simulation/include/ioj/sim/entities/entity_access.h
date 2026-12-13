#pragma once

#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/player/player_spatial_data.h>

#include <cstdint>
#include <span>

namespace ioj::sim {

inline auto contains_entity(std::span<std::uint32_t const> rows, EntityId player_id, EntityId id)
    -> bool {
    if (!is_entity_identity_offset(id)) {
        return false;
    }
    auto const type{id.entity_type()};
    return type == EntityType::PlayerShip
             ? id == player_id
             : rows[entity_identity_offsets[type] + id.index()] != EntityTables::missing_row;
}

void gather_motion(EntityTables const& tables,
                   PlayerSpatialData const& player,
                   EntityRuns const& batch,
                   vectors3f::View locations,
                   vectors3f::View velocities = {},
                   std::span<std::uint8_t> found = {});
} // namespace ioj::sim
