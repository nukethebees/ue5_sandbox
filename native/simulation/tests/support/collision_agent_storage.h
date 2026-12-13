#pragma once
#include "simulation_clock.h"
#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/damage_queue.h>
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
        auto& shared{entity_tables.shared};
        switch (type) {
            case EntityType::PlayerShip:
                assert(player_ids.empty());
                player_ids.push_back(id);
                player_team = team;
                player_health = health;
                break;
            case EntityType::Fighter: {
                fighters.add_defaulted(1);
                auto const added{shared.insert_fighters({&id, 1}, fighters)};
                added.teams.teams()[0] = team;
                EntityTables::initialise_health(
                    added.health.healths(), {&health, 1}, shared.fighter_lookup.view().fighters());
                break;
            }
            case EntityType::Turret: {
                turrets.add_defaulted(1);
                auto const added{shared.insert_turrets({&id, 1}, turrets)};
                added.teams.teams()[0] = team;
                EntityTables::initialise_health(
                    added.health.healths(), {&health, 1}, shared.turret_lookup.view().turrets());
                break;
            }
            case EntityType::CapitalShip: {
                capitals.add_defaulted(1);
                auto const added{shared.insert_capital_ships({&id, 1}, capitals)};
                added.teams.teams()[0] = team;
                EntityTables::initialise_health(added.health.healths(),
                                                {&health, 1},
                                                shared.capital_ship_lookup.view().capitals());
                break;
            }
            default:
                std::unreachable();
        }
        set_location(id, location);
        orient(id, rotation);
        return id;
    }

    void orient(EntityId id, Rotator3f rotation) {
        auto& shared{entity_tables.shared};
        auto const fixed{shared.fixed.view().view_orientations().resolve()};
        auto const q{to_quaternion(rotation)};
        switch (id.entity_type()) {
            case EntityType::Fighter:
                shared.turning.view().view_current().resolve().set(
                    shared.fighter_lookup.const_view().turning()[id.index()].index(), q);
                break;
            case EntityType::CapitalShip:
                fixed.set(shared.capital_ship_lookup.const_view().fixed()[id.index()].index(), q);
                break;
            case EntityType::Turret:
                fixed.set(shared.turret_lookup.const_view().fixed()[id.index()].index(), q);
                break;
            case EntityType::PlayerShip:
                player_transform.rotation = q;
                break;
            default:
                break;
        }
    }

    void set_location(EntityId id, Vector3f location) {
        auto& shared{entity_tables.shared};
        auto const stationary{shared.stationary.view().view_locations().resolve()};
        switch (id.entity_type()) {
            case EntityType::Fighter:
                shared.motion.view().view_locations().resolve().set(
                    shared.fighter_lookup.const_view().motion()[id.index()].index(), location);
                break;
            case EntityType::CapitalShip:
                stationary.set(
                    shared.capital_ship_lookup.const_view().stationary()[id.index()].index(),
                    location);
                break;
            case EntityType::Turret:
                stationary.set(shared.turret_lookup.const_view().stationary()[id.index()].index(),
                               location);
                break;
            case EntityType::PlayerShip:
                player_transform.location = location;
                break;
            default:
                std::unreachable();
        }
    }

    void set(EntityId id, Vector3f location, Rotator3f rotation, Health::value_type health_value) {
        set_location(id, location);
        orient(id, rotation);
        if (id.entity_type() == EntityType::PlayerShip) {
            player_health = Health{health_value};
        } else {
            entity_tables.health_view(id.entity_type()).health(id) = Health{health_value};
        }
    }

    void remove(EntityId id) {
        advance_to(clock, SimulationPhase::Preparation);
        auto const row{find_row(id)};
        assert(row != invalid_entity_row);
        auto& shared{entity_tables.shared};
        switch (id.entity_type()) {
            case EntityType::CapitalShip:
                shared.retire_capital_ships(capitals, {&row, 1}, *std::pmr::get_default_resource());
                break;
            case EntityType::Fighter:
                shared.retire_fighters(fighters, {&row, 1}, *std::pmr::get_default_resource());
                break;
            case EntityType::Turret:
                shared.retire_turrets(turrets, {&row, 1}, *std::pmr::get_default_resource());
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

    auto find_row(EntityId id) const -> std::uint32_t {
        auto find = [id](std::span<EntityId const> ids) {
            auto const found{std::ranges::find(ids, id)};
            return found == ids.end() ? invalid_entity_row
                                      : static_cast<std::uint32_t>(found - ids.begin());
        };
        switch (id.entity_type()) {
            case EntityType::CapitalShip:
                return find(capitals.const_view().entity_ids());
            case EntityType::Fighter:
                return find(fighters.const_view().entity_ids());
            case EntityType::Turret:
                return find(turrets.const_view().entity_ids());
            case EntityType::PlayerShip:
                return find(player_ids);
            default:
                return invalid_entity_row;
        }
        return invalid_entity_row;
    }

    auto player_spatial() const -> std::optional<PlayerSpatialData> {
        if (player_ids.empty() || is_dead(player_health)) {
            return {};
        }
        return PlayerSpatialData{player_ids[0],
                                 player_transform.location,
                                 player_transform.rotation,
                                 player_velocity,
                                 player_team};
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
        grid.rebuild_entity_grid(bounds,
                                 {capitals.const_view(),
                                  fighters.const_view(),
                                  turrets.const_view(),
                                  entity_tables,
                                  player_spatial()});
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
                                 owners.player_health,
                                 0};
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

inline auto observe_entity_row(CollisionAgentStorage const& source, EntityId const id)
    -> std::uint32_t {
    auto const entity{observe_entity(source, id)};
    return entity ? entity->row : invalid_entity_row;
}

}
