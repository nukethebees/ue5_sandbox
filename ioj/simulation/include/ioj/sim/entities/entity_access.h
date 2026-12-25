#pragma once

#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/vectors3f.h>

#include <cstdint>
#include <span>

namespace ioj::sim {

inline auto contains_entity(std::span<std::uint32_t const> rows, EntityId id) -> bool {
    if (!is_entity_identity_offset(id)) {
        return false;
    }
    return rows[entity_identity_offsets[id.entity_type()] + id.index()] !=
           EntityTables::missing_row;
}

void gather_motion(EntityTables const& tables,
                   EntityRuns const& batch,
                   Vectors3f::View<false> locations,
                   Vectors3f::View<false> velocities = {},
                   std::span<std::uint8_t> found = {});
} // namespace ioj::sim
