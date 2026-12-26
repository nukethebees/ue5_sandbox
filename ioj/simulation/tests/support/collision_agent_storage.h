#pragma once
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/vector_projections.h>

namespace ioj::sim::tests {
struct CollisionAgentStorage {
    auto spawn(EntityType type,
               Vector3f location = {},
               Rotator3f rotation = {},
               Health::value_type health_value = 100,
               Team team = Team::Blue) -> EntityId {
        EntityId id;
        ledger.record_spawns(entity_tables.teams(), type, team, {&id, 1});
        entity_tables.append(type, id.index(), 1, Health{health_value});

        set_location(id, location);
        orient(id, rotation);
        auto const row{entity_tables.rows(type)[id.index()]};
        if (is_moving(type)) {
            velocities(entity_tables.motion(type)).set(row, Vector3f{});
        }

        if (is_turning(type)) {
            auto& turning{entity_tables.turning(type)};
            desired(turning).set(row, current(turning)[row]);
            turning.fractions()[row] = 0.f;
        }

        return id;
    }

    void orient(EntityId id, Rotator3f rotation) {
        auto const q{to_quaternion(rotation)};
        auto const type{id.entity_type()};
        auto const row{entity_tables.rows(type)[id.index()]};
        auto const orientations{entity_tables.orientations(type)};
        orientations.set(row, q);
    }
    void set_location(EntityId id, Vector3f location) {
        auto const type{id.entity_type()};
        entity_tables.locations(type).set(entity_tables.rows(type)[id.index()], location);
    }

    void refresh(SpatialQueryManager& queries) const {
        queries.refresh_spatial_index(entity_tables);
    }

    EntityLedger ledger;
    EntityTables entity_tables{};
};

inline auto make_uniform_bounds(Vector3f const half_extents) -> EntityAABBs {
    EntityAABBs bounds;
    for (auto const type : EnumTraits<EntityType>::values) {
        bounds.set_half_extents(type, half_extents);
    }
    return bounds;
}

struct CollisionQueryFixture {
    CollisionAgentStorage owners;
    SpatialQueryManager queries{ValidCollisionGridSpec{{{8, 8, 8}, {100.f, 100.f, 100.f}}},
                                make_uniform_bounds({10.f, 10.f, 10.f})};
};

}
