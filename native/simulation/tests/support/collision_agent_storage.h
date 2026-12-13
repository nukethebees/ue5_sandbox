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
        auto append = [&]<EntityType Type>(auto& storage) {
            auto const row{storage.num()};
            storage.add_defaulted(1);
            auto const out{storage.view()};
            out.entity_ids()[row] = id;
            set_vector(out.view_locations().resolve(), row, location);
            if constexpr (Type == EntityType::Fighter) {
                set_vector(out.view_aim_directions(), row, forward_direction(rotation));
            } else {
                out.view_rotations().resolve().set(row, to_quaternion(rotation));
            }
            health_table.initialise_entities<Type>({&id, 1}, health);
            out.teams()[row] = team;
        };
        switch (type) {
            case EntityType::CapitalShip:
                append.operator()<EntityType::CapitalShip>(capitals);
                break;
            case EntityType::Fighter:
                append.operator()<EntityType::Fighter>(fighters);
                break;
            case EntityType::Turret:
                append.operator()<EntityType::Turret>(turrets);
                break;
            case EntityType::PlayerShip:
                assert(player_ids.empty());
                player_ids.push_back(id);
                player_transform.location = {location.x(), location.y(), location.z()};
                player_transform.rotation =
                    to_quaternion(Rotator3d{rotation.pitch, rotation.yaw, rotation.roll});
                health_table.initialise_entities<EntityType::PlayerShip>({&id, 1}, health);
                player_team = team;
                break;
            default:
                assert(false);
                break;
        }
        auto& shared{entity_tables.shared};
        switch (type) {
            case EntityType::PlayerShip:
                shared.insert_player_ships({&id, 1}).teams.teams()[0] = team;
                break;
            case EntityType::Fighter:
                shared.insert_fighters({&id, 1}).teams.teams()[0] = team;
                break;
            case EntityType::Turret:
                shared.insert_turrets({&id, 1}).teams.teams()[0] = team;
                break;
            case EntityType::CapitalShip:
                shared.insert_capital_ships({&id, 1}).teams.teams()[0] = team;
                break;
            default:
                std::unreachable();
        }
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
            default:
                break;
        }
    }

    void set(EntityId id, Vector3f location, Rotator3f rotation, Health::value_type health_value) {
        Health const health{health_value};
        orient(id, rotation);
        auto const row{find_row(id)};
        assert(row != EntityInstanceHandle::invalid_value);
        switch (id.entity_type()) {
            case EntityType::CapitalShip: {
                auto out{capitals.view()};
                set_vector(out.view_locations().resolve(), row, location);
                out.view_rotations().resolve().set(row, to_quaternion(rotation));
                health_table.view<EntityType::CapitalShip>().set_health(id, health);
                break;
            }
            case EntityType::Fighter: {
                auto out{fighters.view()};
                set_vector(out.view_locations().resolve(), row, location);
                set_vector(out.view_aim_directions(), row, forward_direction(rotation));
                health_table.view<EntityType::Fighter>().set_health(id, health);
                break;
            }
            case EntityType::Turret: {
                auto out{turrets.view()};
                set_vector(out.view_locations().resolve(), row, location);
                out.view_rotations().resolve().set(row, to_quaternion(rotation));
                health_table.view<EntityType::Turret>().set_health(id, health);
                break;
            }
            case EntityType::PlayerShip:
                player_transform.location = {location.x(), location.y(), location.z()};
                player_transform.rotation =
                    to_quaternion(Rotator3d{rotation.pitch, rotation.yaw, rotation.roll});
                health_table.view<EntityType::PlayerShip>().set_health(id, health);
                break;
            default:
                assert(false);
                break;
        }
    }

    void remove(EntityId id) {
        advance_to(clock, SimulationPhase::Preparation);
        auto const row{find_row(id)};
        assert(row != EntityInstanceHandle::invalid_value);
        entity_tables.lookups.for_type(id.entity_type()).retire({&id, 1});
        switch (id.entity_type()) {
            case EntityType::CapitalShip:
                capitals.remove_at_swap(row, 1);
                break;
            case EntityType::Fighter:
                fighters.remove_at_swap(row, 1);
                break;
            case EntityType::Turret:
                turrets.remove_at_swap(row, 1);
                break;
            case EntityType::PlayerShip:
                player_ids.clear();
                break;
            default:
                assert(false);
                break;
        }
    }

    void publish() {
        advance_to(clock, SimulationPhase::Preparation);
        auto const capital_rows{capitals.const_view()};
        auto const fighter_rows{fighters.const_view()};
        auto const turret_rows{turrets.const_view()};
        auto& shared{entity_tables.shared};
        auto const motion{shared.motion.view()};
        auto const stationary{shared.stationary.view().view_locations().resolve()};
        for (auto id : fighter_rows.entity_ids()) {
            auto const slot{shared.fighter_lookup.const_view().motion()[id.index()].index()};
            auto const row{find_row(id)};
            motion.view_locations().resolve().set(slot,
                                                  fighter_rows.view_locations().resolve()[row]);
            motion.view_velocities().resolve().set(slot,
                                                   fighter_rows.view_velocities().resolve()[row]);
        }
        for (auto id : capital_rows.entity_ids()) {
            stationary.set(shared.capital_ship_lookup.const_view().stationary()[id.index()].index(),
                           capital_rows.view_locations().resolve()[find_row(id)]);
        }
        for (auto id : turret_rows.entity_ids()) {
            stationary.set(shared.turret_lookup.const_view().stationary()[id.index()].index(),
                           turret_rows.view_locations().resolve()[find_row(id)]);
        }
        entity_tables.publish<EntityType::CapitalShip>(capital_rows.entity_ids());
        entity_tables.publish<EntityType::Fighter>(fighter_rows.entity_ids());
        entity_tables.publish<EntityType::Turret>(turret_rows.entity_ids());
        entity_tables.publish<EntityType::PlayerShip>(player_ids);
        advance_to(clock, SimulationPhase::Thinking);
    }

    auto find_row(EntityId id) const -> std::uint32_t {
        auto find = [id](std::span<EntityId const> ids) {
            auto const found{std::ranges::find(ids, id)};
            return found == ids.end() ? EntityInstanceHandle::invalid_value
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
                return EntityInstanceHandle::invalid_value;
        }
        return EntityInstanceHandle::invalid_value;
    }

    auto player_spatial() const -> std::optional<PlayerSpatialData> {
        if (player_ids.empty()) {
            return {};
        }
        return PlayerSpatialData{player_ids[0],
                                 Vector3f{player_transform.location},
                                 to_quaternion(Rotator3f{player_transform.rotator()})};
    }
    void bind_motion(SpatialQueryManager& queries) const {
        SpatialQueryManagerTestAccess::set_motion(
            queries, EntityType::CapitalShip, capitals.const_view().view_locations().resolve());
        SpatialQueryManagerTestAccess::set_motion(
            queries,
            EntityType::Fighter,
            fighters.const_view().view_locations().resolve(),
            fighters.const_view().view_velocities().resolve());
        SpatialQueryManagerTestAccess::set_motion(
            queries, EntityType::Turret, turrets.const_view().view_locations().resolve());
        if (player_ids.empty()) {
            SpatialQueryManagerTestAccess::set_motion(queries, EntityType::PlayerShip, {});
        } else {
            SpatialQueryManagerTestAccess::set_player_motion(
                queries, Vector3f{player_transform.location}, Vector3f{player_velocity});
        }
    }
    void refresh(SpatialQueryManager& queries) const {
        bind_motion(queries);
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
    HealthTable& health_table{entity_tables.health};
    CapitalEntityData capitals;
    FighterEntityData fighters;
    TurretEntityData turrets;
    std::vector<EntityId> player_ids;
    Transform3f player_transform;
    Vector3f player_velocity{};
    Team player_team{};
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
                                 owners.health_table.health(id),
                                 0};
    }
    auto observe = [&]<EntityType Type>(auto entities, vectors3f::ConstView velocities = {}) {
        return observe_entity_columns(id,
                                      entities.entity_ids(),
                                      entities.view_locations().resolve(),
                                      velocities,
                                      owners.health_table.const_view<Type>(),
                                      entities.teams());
    };
    switch (id.entity_type()) {
        case EntityType::CapitalShip:
            return observe.operator()<EntityType::CapitalShip>(owners.capitals.const_view());
        case EntityType::Fighter: {
            auto const entities{owners.fighters.const_view()};
            return observe.operator()<EntityType::Fighter>(entities,
                                                           entities.view_velocities().resolve());
        }
        case EntityType::Turret:
            return observe.operator()<EntityType::Turret>(owners.turrets.const_view());
        default:
            return {};
    }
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
    -> EntityFrameIndex::value_type {
    auto const entity{observe_entity(source, id)};
    return entity ? entity->row : EntityInstanceHandle::invalid_value;
}

}
