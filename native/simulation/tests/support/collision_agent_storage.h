#pragma once
#include "simulation_clock.h"
#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/repair_craft/repair_craft_entity_data.h>
#include <ioj/sim/spinners/spinner_entity_data.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/testing/spatial_query_manager_test_access.h>
#include <ioj/sim/turrets/turret_entity_data.h>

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
        entity_tables.locations.initialise(id, Vector3d{location});
        entity_tables.orientations.initialise(id, Quaternion4d{to_quaternion(rotation)});
        if (VelocityTable::is_supported_type(type)) {
            entity_tables.velocities.initialise(id);
        }
        auto append = [&]<EntityType Type>(auto& storage) {
            auto const row{storage.num()};
            storage.add_defaulted(1);
            auto const out{storage.view()};
            out.entity_ids()[row] = id;
            if constexpr (Type == EntityType::Fighter) {
                set_vector(out.view_aim_directions(), row, forward_direction(rotation));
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
            case EntityType::RepairCraft:
                append.operator()<EntityType::RepairCraft>(repair_craft);
                break;
            case EntityType::TubeSpinner: {
                auto const row{spinners.num()};
                spinners.add_defaulted(1);
                auto out{spinners.view()};
                out.entity_ids()[row] = id;
                break;
            }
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
        return id;
    }

    void set(EntityId id, Vector3f location, Rotator3f rotation, Health::value_type health_value) {
        Health const health{health_value};
        auto const row{find_row(id)};
        assert(row != EntityInstanceHandle::invalid_value);
        entity_tables.locations.view(id.entity_type()).set(id, Vector3d{location});
        entity_tables.orientations.plan(id, Quaternion4d{to_quaternion(rotation)});
        entity_tables.orientations.commit_planned();
        switch (id.entity_type()) {
            case EntityType::CapitalShip: {
                health_table.view<EntityType::CapitalShip>().set_health(id, health);
                break;
            }
            case EntityType::Fighter: {
                auto out{fighters.view()};
                set_vector(out.view_aim_directions(), row, forward_direction(rotation));
                health_table.view<EntityType::Fighter>().set_health(id, health);
                break;
            }
            case EntityType::Turret: {
                health_table.view<EntityType::Turret>().set_health(id, health);
                break;
            }
            case EntityType::RepairCraft: {
                health_table.view<EntityType::RepairCraft>().set_health(id, health);
                break;
            }
            case EntityType::TubeSpinner: {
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
            case EntityType::RepairCraft:
                repair_craft.remove_at_swap(row, 1);
                break;
            case EntityType::TubeSpinner:
                spinners.remove_at_swap(row, 1);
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
        auto const repair_rows{repair_craft.const_view()};
        entity_tables.gather_motion(EntityType::CapitalShip, capital_rows.entity_ids());
        entity_tables.gather_motion(EntityType::Fighter, fighter_rows.entity_ids());
        entity_tables.gather_motion(EntityType::Turret, turret_rows.entity_ids());
        entity_tables.gather_motion(EntityType::RepairCraft, repair_rows.entity_ids());
        entity_tables.gather_motion(EntityType::TubeSpinner, spinners.const_view().entity_ids());
        entity_tables.gather_motion(EntityType::PlayerShip, player_ids);
        entity_tables.publish<EntityType::CapitalShip>(
            capital_rows.entity_ids(), capital_rows.teams(), Health{100});
        entity_tables.publish<EntityType::Fighter>(
            fighter_rows.entity_ids(), fighter_rows.teams(), Health{100});
        entity_tables.publish<EntityType::Turret>(
            turret_rows.entity_ids(), turret_rows.teams(), Health{100});
        entity_tables.publish<EntityType::RepairCraft>(
            repair_rows.entity_ids(), repair_rows.teams(), Health{100});
        entity_tables.publish<EntityType::TubeSpinner>(
            spinners.const_view().entity_ids(), {}, Health{1});
        entity_tables.publish<EntityType::PlayerShip>(
            player_ids,
            player_ids.empty() ? std::span<Team const>{} : std::span<Team const>{&player_team, 1},
            Health{100});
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
            case EntityType::RepairCraft:
                return find(repair_craft.const_view().entity_ids());
            case EntityType::TubeSpinner:
                return find(spinners.const_view().entity_ids());
            case EntityType::PlayerShip:
                return find(player_ids);
            default:
                return EntityInstanceHandle::invalid_value;
        }
        return EntityInstanceHandle::invalid_value;
    }

    void refresh(SpatialQueryManager& queries) const {
        SpatialQueryManagerTestAccess::bind_motion(queries, entity_tables);
        rebuild(SpatialQueryManagerTestAccess::uniform_grid(queries),
                queries.local_entity_bounds());
    }
    void rebuild(collision::CollisionUniformGrid& grid,
                 collision::EntityAABBs const& bounds) const {
        collision::CollisionGridEntities entities{
            health_table, entity_tables.locations, entity_tables.orientations};
        entities.ids[EntityType::CapitalShip] = capitals.const_view().entity_ids();
        entities.ids[EntityType::Turret] = turrets.const_view().entity_ids();
        entities.ids[EntityType::Fighter] = fighters.const_view().entity_ids();
        entities.ids[EntityType::RepairCraft] = repair_craft.const_view().entity_ids();
        entities.ids[EntityType::TubeSpinner] = spinners.const_view().entity_ids();
        entities.ids[EntityType::PlayerShip] = player_ids;
        grid.rebuild_entity_grid(bounds, entities);
    }

    SimClock clock;
    EntityLedger ledger;
    DamageQueue damage_queue;
    EntityTables entity_tables{};
    HealthTable& health_table{entity_tables.health};
    CapitalEntityData capitals;
    FighterEntityData fighters;
    TurretEntityData turrets;
    SpinnerEntityData spinners;
    RepairCraftEntityData repair_craft;
    std::vector<EntityId> player_ids;
    Transform3d player_transform;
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
    auto const row{owners.find_row(id)};
    if (row == EntityInstanceHandle::invalid_value) {
        return {};
    }
    auto const type{id.entity_type()};
    auto team{Team::White};
    switch (type) {
        case EntityType::PlayerShip:
            team = owners.player_team;
            break;
        case EntityType::CapitalShip:
            team = owners.capitals.const_view().teams()[row];
            break;
        case EntityType::Fighter:
            team = owners.fighters.const_view().teams()[row];
            break;
        case EntityType::Turret:
            team = owners.turrets.const_view().teams()[row];
            break;
        case EntityType::RepairCraft:
            team = owners.repair_craft.const_view().teams()[row];
            break;
        case EntityType::TubeSpinner:
            break;
        case EntityType::Mine:
        case EntityType::Asteroid:
        case EntityType::PowerNode:
        case EntityType::PointsFactory:
        case EntityType::ResourceBuilding:
        case EntityType::ResourceDeposit:
        case EntityType::Transport:
        case EntityType::MissilePlatform:
        case EntityType::Missile:
            return {};
    }
    return EntityObservation{Vector3f{owners.entity_tables.locations.const_view(type)[id]},
                             VelocityTable::is_supported_type(type)
                                 ? Vector3f{owners.entity_tables.velocities.const_view(type)[id]}
                                 : Vector3f{},
                             team,
                             is_damageable(type) ? owners.health_table.health(id) : Health{1},
                             row};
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
