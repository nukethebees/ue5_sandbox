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

inline auto observe_entity(EntityTables const& tables, EntityLedger const& ledger, EntityId id)
    -> std::optional<EntityObservation> {
    if (!id.is_valid() || !tables.contains(id)) {
        return {};
    }
    auto const type{id.entity_type()};
    EntityObservation result{.location = tables.location(id),
                             .team = is_hull(type) ? ledger.team(id) : Team::White,
                             .health = is_hull(type) ? tables.health(id) : Health{1}};
    if (is_moving(type)) {
        result.velocity = tables.velocity(id);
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
        return EntityObservation{Vector3f{state.transform.location},
                                 Vector3f{state.velocity},
                                 simulation.entity_ledger().team(id),
                                 simulation.entity_tables().health(id)};
    }
    return observe_entity(simulation.entity_tables(), simulation.entity_ledger(), id);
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
