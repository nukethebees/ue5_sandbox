#pragma once
#include "simulation_clock.h"
#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/testing/spatial_query_manager_test_access.h>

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
        ledger.record_spawns(type, team, health, {&id, 1});
        switch (type) {
            case EntityType::PlayerShip:
                assert(player_ids.empty());
                player_ids.push_back(id);
                player_team = team;
                player_health = health;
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
            EntityRuns const batch{{&id, 1}};
            entity_tables.add_defaulted(batch);
            entity_tables.teams().scatter(batch, {&team, 1});
            entity_tables.health(id) = health;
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
            entity_tables.set_orientation(id, q);
        }
    }
    void set_location(EntityId id, Vector3f location) {
        if (id.entity_type() == EntityType::PlayerShip) {
            player_transform.location = location;
        } else {
            entity_tables.set_location(id, location);
        }
    }

    void set(EntityId id, Vector3f location, Rotator3f rotation, Health::value_type health_value) {
        set_location(id, location);
        orient(id, rotation);
        if (id.entity_type() == EntityType::PlayerShip) {
            player_health = Health{health_value};
        } else {
            entity_tables.health(id) = Health{health_value};
        }
    }

    void remove(EntityId id) {
        advance_to(clock, SimulationPhase::Preparation);
        auto& scratch{*std::pmr::get_default_resource()};
        switch (id.entity_type()) {
            case EntityType::CapitalShip:
                entity_tables.remove_capitals(capitals, {&id, 1}, scratch);
                break;
            case EntityType::Fighter:
                entity_tables.remove_fighters(fighters, {&id, 1}, scratch);
                break;
            case EntityType::Turret:
                entity_tables.remove_turrets(turrets, {&id, 1}, scratch);
                break;
            case EntityType::PlayerShip:
                player_ids.clear();
                break;
            default:
                assert(false);
                break;
        }
    }

    void publish() { advance_to(clock, SimulationPhase::Thinking); }

    auto player_spatial() const -> std::optional<PlayerSpatialData> {
        if (player_ids.empty() || is_dead(player_health)) {
            return {};
        }
        return PlayerSpatialData{player_ids[0],
                                 player_transform.location,
                                 player_transform.rotation,
                                 player_velocity,
                                 player_team,
                                 player_health};
    }
    auto access() const -> EntityAccess {
        return {entity_tables, player_spatial().value_or(PlayerSpatialData{})};
    }
    void refresh(SpatialQueryManager& queries) const {
        rebuild(SpatialQueryManagerTestAccess::uniform_grid(queries),
                queries.local_entity_bounds());
    }
    void rebuild(collision::CollisionUniformGrid& grid,
                 collision::EntityAABBs const& bounds) const {
        using enum EntityType;
        std::array const batches{
            collision::collision_batch(
                entity_tables, CapitalShip, capitals.const_view().entity_ids()),
            collision::collision_batch(entity_tables, Turret, turrets.const_view().entity_ids()),
            collision::collision_batch(entity_tables, Fighter, fighters.const_view().entity_ids()),
        };
        grid.rebuild_entity_grid(bounds, {access(), batches});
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
    Team player_team{};
    Health player_health{};
};

struct CollisionQueryFixture {
    void initialise_queries() {
        for (auto const type : EnumTraits<EntityType>::values) {
            bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
        }
        queries.initialise({{8, 8, 8}, {{100.f, 100.f, 100.f}}}, bounds);
    }

    void rebuild() {
        owners.publish();
        owners.refresh(queries);
    }

    CollisionAgentStorage owners;
    SpatialQueryManager queries{};
    collision::EntityAABBs bounds;
};

inline auto observe_entity(CollisionAgentStorage const& owners, EntityId const id)
    -> std::optional<EntityObservation> {
    if (id.entity_type() == EntityType::PlayerShip) {
        if (owners.player_ids.empty() || owners.player_ids.front() != id) {
            return {};
        }

        return EntityObservation{Vector3f{owners.player_transform.location},
                                 Vector3f{owners.player_velocity},
                                 owners.player_team,
                                 owners.player_health};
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
