#pragma once

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/levels/level_sim.h>

#include <optional>

namespace ioj::sim {
struct EntityObservation {
    Vector3f location{};
    Vector3f velocity{};
    Team team{};
    Health health{};
};

inline auto observe_entity(LevelSim const& simulation, EntityId id)
    -> std::optional<EntityObservation> {
    if (!is_entity_identity_offset(id)) {
        return {};
    }
    auto const& tables{simulation.entity_tables()};
    auto const type{id.entity_type()};
    auto const row{tables.rows(type)[id.index()]};
    if (row == EntityTables::missing_row) {
        return {};
    }
    EntityObservation result{.location = tables.locations(type)[row],
                             .team = is_team_agent(type) ? tables.teams()[team_agent_index(id)]
                                                         : Team::White,
                             .health = is_health_bearing(type) ? tables.healths()[id] : Health{1}};
    if (is_moving(type)) {
        result.velocity = tables.motion(type).velocities()[row];
    }
    return result;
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
