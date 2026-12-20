#pragma once
#include <ioj/column_math.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_geometry.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>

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
        entity_tables.append(type, id.index(), 1);

        entity_tables.healths()[team_agent_index(id)] = health;
        set_location(id, location);
        orient(id, rotation);
        return id;
    }

    void orient(EntityId id, Rotator3f rotation) {
        auto const q{to_quaternion(rotation)};
        auto const type{id.entity_type()};
        entity_tables.orientations(type).set(entity_tables.rows(type)[id.index()], q);
    }
    void set_location(EntityId id, Vector3f location) {
        auto const type{id.entity_type()};
        entity_tables.locations(type).set(entity_tables.rows(type)[id.index()], location);
    }

    void refresh(CollisionGrid& collision_grid) const {
        collision_grid.refresh_spatial_index(entity_tables);
    }

    EntityLedger ledger;
    EntityTables entity_tables{};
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
    CollisionGrid collision_grid{
        collision::ValidCollisionGridSpec{{{8, 8, 8}, {100.f, 100.f, 100.f}}},
        make_uniform_bounds({10.f, 10.f, 10.f})};
};

}
