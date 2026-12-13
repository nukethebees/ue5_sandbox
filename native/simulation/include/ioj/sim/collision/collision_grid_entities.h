#pragma once
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/player/player_spatial_data.h>

namespace ioj::sim::collision {
struct CollisionBatch {
    std::span<EntityId const> ids;
    vectors3f::ConstView locations;
    quaternion4fs::ConstView orientations;
};
inline auto collision_batch(EntityTables const& tables,
                            EntityType type,
                            std::span<EntityId const> ids) -> CollisionBatch {
    return {ids,
            tables.locations(type),
            is_turning(type) || is_fixed_orientation(type) ? tables.orientations(type)
                                                           : quaternion4fs::ConstView{}};
}
struct CollisionGridEntities {
    EntityTables const& tables;
    PlayerSpatialData player;
    std::span<CollisionBatch const> batches;
};
}
