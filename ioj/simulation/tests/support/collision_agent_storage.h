#pragma once
#include <ioj/column_math.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/player/player_spatial_data.h>

namespace ioj::sim::tests {
struct CollisionAgentStorage {
    auto spawn(EntityType type,
               Vector3f location = {},
               Rotator3f rotation = {},
               Health::value_type health_value = 100,
               Team team = Team::Blue) -> EntityId {
        Health const health{health_value};
        EntityId id;
        ledger.record_spawns(entity_tables.teams(), type, team, health, {&id, 1});
        if (type == EntityType::PlayerShip) {
            player.id = id;
        } else {
            entity_tables.append(type, id.index(), 1);
        }

        entity_tables.healths()[team_agent_index(id)] = health;
        set_location(id, location);
        orient(id, rotation);
        return id;
    }

    void orient(EntityId id, Rotator3f rotation) {
        auto const q{to_quaternion(rotation)};
        if (id.entity_type() == EntityType::PlayerShip) {
            player.orientation = q;
        } else {
            auto const type{id.entity_type()};
            entity_tables.orientations(type).set(entity_tables.rows(type)[id.index()], q);
        }
    }
    void set_location(EntityId id, Vector3f location) {
        if (id.entity_type() == EntityType::PlayerShip) {
            player.location = location;
        } else {
            auto const type{id.entity_type()};
            entity_tables.locations(type).set(entity_tables.rows(type)[id.index()], location);
        }
    }

    void refresh(SpatialQueryManager& queries) const {
        queries.refresh_spatial_index(entity_tables, player);
    }

    EntityLedger ledger;
    EntityTables entity_tables{};
    PlayerSpatialData player{};
};

inline auto make_uniform_bounds(Vector3f const half_extents) -> collision::EntityAABBs {
    collision::EntityAABBs bounds;
    for (auto const type : EnumTraits<EntityType>::values) {
        bounds.set_half_extents(type, half_extents);
    }
    return bounds;
}

struct CollisionQueryFixture {
    CollisionAgentStorage owners;
    SpatialQueryManager queries{
        collision::ValidCollisionGridSpec{{{8, 8, 8}, {100.f, 100.f, 100.f}}},
        make_uniform_bounds({10.f, 10.f, 10.f})};
};

}
