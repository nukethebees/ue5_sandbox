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
};

inline auto observe_entity(EntityTables const& tables, EntityId id)
    -> std::optional<EntityObservation> {
    if (!is_entity_identity_offset(id)) {
        return {};
    }
    auto const type{id.entity_type()};
    auto const row{tables.rows(type)[id.index()]};
    if (row == EntityTables::missing_row) {
        return {};
    }
    EntityObservation result{.location = tables.locations(type)[row],
                             .team = is_hull(type) ? tables.teams(type)[id.index()] : Team::White,
                             .health =
                                 is_hull(type) ? tables.healths(type)[id.index()] : Health{1}};
    if (is_moving(type)) {
        result.velocity = tables.motion(type).view_velocities().resolve()[row];
    }
    return result;
}

inline auto observe_entity(LevelSim const& simulation, EntityId const id)
    -> std::optional<EntityObservation> {
    if (!id.is_valid()) {
        return {};
    }
    if (id.entity_type() == EntityType::PlayerShip) {
        auto const* player{simulation.player_ship_simulation()};
        if (!player || player->unique_entity_id != id ||
            !player->is_alive(simulation.entity_tables())) {
            return {};
        }
        auto const& state{player->physical_state()};
        return EntityObservation{
            Vector3f{state.transform.location},
            Vector3f{state.velocity},
            simulation.entity_tables().teams(EntityType::PlayerShip)[id.index()],
            simulation.entity_tables().healths(EntityType::PlayerShip)[id.index()]};
    }
    return observe_entity(simulation.entity_tables(), id);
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

} // namespace ioj::sim
