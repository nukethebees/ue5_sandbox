#pragma once
#include "simulation_clock.h"
#include <ioj/column_math.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/testing/spatial_query_manager_test_access.h>

#include <algorithm>
#include <array>

namespace ioj::sim::tests {
struct CollisionAgentStorage {
    auto spawn(EntityType type,
               Vector3f location = {},
               Rotator3f rotation = {},
               Health::value_type health_value = 100,
               Team team = Team::Blue) -> EntityId {
        advance_to(clock, SimulationPhase::Preparation);
        Health const health{health_value};
        EntityId id;
        ledger.record_spawns(entity_tables.teams(), type, team, health, {&id, 1});
        switch (type) {
            case EntityType::PlayerShip:
                assert(player_ids.empty());
                player_ids.push_back(id);
                entity_tables.healths()[team_agent_index(id)] = health;
                break;
            case EntityType::Fighter:
                fighters.add_defaulted(1);
                fighters.right(1).entity_ids()[0] = id;
                break;
            case EntityType::Turret:
                turrets.add_defaulted(1);
                turrets.right(1).entity_ids()[0] = id;
                break;
            case EntityType::CapitalShip:
                capitals.add(id);
                break;
            default:
                std::unreachable();
        }
        if (type != EntityType::PlayerShip) {
            entity_tables.append(type, id.index(), 1);
            entity_tables.healths()[team_agent_index(id)] = health;
        }
        set_location(id, location);
        orient(id, rotation);
        return id;
    }

    void orient(EntityId id, Rotator3f rotation) {
        auto const q{to_quaternion(rotation)};
        if (id.entity_type() == EntityType::PlayerShip) {
            player_transform.rotation = q;
        } else {
            auto const type{id.entity_type()};
            entity_tables.orientations(type).set(entity_tables.rows(type)[id.index()], q);
        }
    }
    void set_location(EntityId id, Vector3f location) {
        if (id.entity_type() == EntityType::PlayerShip) {
            player_transform.location = location;
        } else {
            auto const type{id.entity_type()};
            entity_tables.locations(type).set(entity_tables.rows(type)[id.index()], location);
        }
    }

    void set(EntityId id, Vector3f location, Rotator3f rotation, Health::value_type health_value) {
        set_location(id, location);
        orient(id, rotation);
        entity_tables.healths()[team_agent_index(id)] = Health{health_value};
    }

    void remove(EntityId id) {
        advance_to(clock, SimulationPhase::Preparation);
        if (id.entity_type() == EntityType::PlayerShip) {
            player_ids.clear();
            return;
        }
        entity_tables.remove({&id, 1});
        remove_local(id);
    }

    void remove_local(EntityId id) {
        auto const erase{[id](auto& storage) {
            auto const ids{storage.entity_ids()};
            auto const it{std::ranges::find(ids, id)};
            assert(it != ids.end());
            storage.remove_at_swap(static_cast<std::uint32_t>(it - ids.begin()), 1);
        }};
        switch (id.entity_type()) {
            case EntityType::CapitalShip:
                erase(capitals);
                break;
            case EntityType::Fighter:
                erase(fighters);
                break;
            case EntityType::Turret:
                erase(turrets);
                break;
            default:
                assert(false);
                break;
        }
    }

    void publish() { advance_to(clock, SimulationPhase::Thinking); }

    auto player_spatial() const -> PlayerSpatialData {
        if (player_ids.empty() ||
            is_dead(entity_tables.healths()[team_agent_index(player_ids.front())])) {
            return {};
        }
        return PlayerSpatialData{
            player_ids[0], player_transform.location, player_transform.rotation, player_velocity};
    }
    void refresh(SpatialQueryManager& queries) const {
        rebuild(SpatialQueryManagerTestAccess::uniform_grid(queries),
                queries.local_entity_bounds());
    }
    void rebuild(collision::CollisionUniformGrid& grid,
                 collision::EntityAABBs const& bounds) const {
        using enum EntityType;
        std::array const batches{
            collision::collision_batch(entity_tables, CapitalShip),
            collision::collision_batch(entity_tables, Turret),
            collision::collision_batch(entity_tables, Fighter),
        };
        grid.rebuild_entity_grid(bounds, {entity_tables, player_spatial(), batches});
    }

    SimClock clock;
    EntityLedger ledger;
    DamageQueue damage_queue;
    EntityTables entity_tables{};
    CapitalEntityData capitals;
    FighterEntityData fighters;
    TurretEntityData turrets;
    std::vector<EntityId> player_ids;
    Transform3f player_transform;
    Vector3f player_velocity{};
};

inline auto make_uniform_bounds(Vector3f const half_extents) -> collision::EntityAABBs {
    collision::EntityAABBs bounds;
    for (auto const type : EnumTraits<EntityType>::values) {
        bounds.set_half_extents(type, half_extents);
    }
    return bounds;
}

struct CollisionQueryFixture {
    void rebuild() {
        owners.publish();
        owners.refresh(queries);
    }

    CollisionAgentStorage owners;
    SpatialQueryManager queries{
        collision::ValidCollisionGridSpec{{{8, 8, 8}, {100.f, 100.f, 100.f}}},
        make_uniform_bounds({10.f, 10.f, 10.f})};
};

inline auto observe_entity(CollisionAgentStorage const& owners, EntityId const id)
    -> std::optional<EntityObservation> {
    if (id.entity_type() == EntityType::PlayerShip) {
        if (owners.player_ids.empty() || owners.player_ids.front() != id) {
            return {};
        }

        auto const index{team_agent_index(id)};
        return EntityObservation{Vector3f{owners.player_transform.location},
                                 Vector3f{owners.player_velocity},
                                 owners.entity_tables.teams()[index],
                                 owners.entity_tables.healths()[index]};
    }
    return sim::observe_entity(owners.entity_tables, id);
}

inline auto observe_live_entity(CollisionAgentStorage const& source, EntityId const id)
    -> std::optional<EntityObservation> {
    auto result{observe_entity(source, id)};
    if (result && is_dead(result->health)) {
        result.reset();
    }
    return result;
}

inline auto entity_is_alive(CollisionAgentStorage const& source, EntityId const id) -> bool {
    return observe_live_entity(source, id).has_value();
}

}
