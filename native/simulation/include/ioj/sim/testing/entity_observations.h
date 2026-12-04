#pragma once

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_sim.h>

#include <optional>

namespace ioj::sim {
struct EntityObservation {
    Vector3f location{};
    Vector3f velocity{};
    Team team{};
    Health health{};
    EntityFrameIndex::value_type row{};
};

// Inspect current storage without extending a published frame handle's lifetime.
inline auto observe_entity_columns(EntityId const id,
                                   std::span<EntityId const> ids,
                                   vectors3f::ConstView locations,
                                   vectors3f::ConstView velocities,
                                   HealthConstView healths,
                                   std::span<Team const> teams)
    -> std::optional<EntityObservation> {
    auto const found{std::ranges::find(ids, id)};
    if (found == ids.end()) {
        return {};
    }
    auto const row{static_cast<EntityFrameIndex::value_type>(found - ids.begin())};
    return EntityObservation{locations[row],
                             velocities.is_empty() ? Vector3f{} : velocities[row],
                             teams.empty() ? Team::White : teams[row],
                             healths.is_empty() ? Health{1} : healths.health(id),
                             row};
}

inline auto observe_entity(LevelSim const& simulation, EntityId const id)
    -> std::optional<EntityObservation> {
    if (!id.is_valid()) {
        return {};
    }
    auto const access{simulation.read_access()};
    if (id.entity_type() == EntityType::PlayerShip) {
        auto const* player{simulation.player_ship_simulation()};
        if (!player || player->unique_entity_id != id ||
            !player->is_alive(simulation.entity_tables().health)) {
            return {};
        }
        auto const& state{player->physical_state()};
        return EntityObservation{Vector3f{state.transform.location},
                                 Vector3f{state.velocity},
                                 player->team,
                                 player->health(simulation.entity_tables().health).health,
                                 0};
    }
    switch (id.entity_type()) {
        case EntityType::CapitalShip: {
            auto const& view{access.capitals()};
            auto const entities{view.get_entities()};
            return observe_entity_columns(
                id,
                entities.entity_ids(),
                access.entity_tables().locations.rows(id.entity_type()),
                access.entity_tables().velocities.rows(EntityType::CapitalShip),
                access.entity_tables().health.const_view<EntityType::CapitalShip>(),
                entities.teams());
        }
        case EntityType::Fighter: {
            auto const& view{access.fighters()};
            auto const entities{view.entities()};
            return observe_entity_columns(
                id,
                entities.entity_ids(),
                access.entity_tables().locations.rows(id.entity_type()),
                access.entity_tables().velocities.rows(id.entity_type()),
                simulation.entity_tables().health.const_view<EntityType::Fighter>(),
                entities.teams());
        }
        case EntityType::Turret: {
            auto const& view{access.turrets()};
            auto const entities{view.get_entities()};
            return observe_entity_columns(
                id,
                entities.entity_ids(),
                access.entity_tables().locations.rows(id.entity_type()),
                {},
                access.entity_tables().health.const_view<EntityType::Turret>(),
                entities.teams());
        }
        case EntityType::RepairCraft: {
            auto const entities{access.repair_craft().get_entities()};
            return observe_entity_columns(
                id,
                entities.entity_ids(),
                access.entity_tables().locations.rows(id.entity_type()),
                access.entity_tables().velocities.rows(id.entity_type()),
                access.entity_tables().health.const_view<EntityType::RepairCraft>(),
                entities.teams());
        }
        case EntityType::TubeSpinner: {
            auto const& view{access.spinners()};
            auto const entities{view.get_entities()};
            return observe_entity_columns(id,
                                          entities.entity_ids(),
                                          access.entity_tables().locations.rows(id.entity_type()),
                                          {},
                                          {},
                                          {});
        }
        default:
            return {};
    }
}

inline auto observe_live_entity(LevelSim const& source, EntityId const id)
    -> std::optional<EntityObservation> {
    auto result{observe_entity(source, id)};
    if (result && is_dead(result->health)) {
        result.reset();
    }
    return result;
}

inline auto entity_is_alive(LevelSim const& source, EntityId const id) -> bool {
    return observe_live_entity(source, id).has_value();
}

inline auto observe_entity_row(LevelSim const& source, EntityId const id)
    -> EntityFrameIndex::value_type {
    auto const entity{observe_entity(source, id)};
    return entity ? entity->row : EntityInstanceHandle::invalid_value;
}
} // namespace ioj::sim
