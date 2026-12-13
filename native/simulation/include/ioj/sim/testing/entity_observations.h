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
    std::uint32_t row{};
};

inline constexpr auto invalid_entity_row{FighterRow::invalid_value};

inline auto observe_entity(EntityTables const& tables, EntityId id)
    -> std::optional<EntityObservation> {
    if (!id.is_valid() || !tables.contains(id)) {
        return {};
    }
    auto const type{id.entity_type()};
    auto const index{id.index()};
    EntityObservation result{.location = tables.location(id),
                             .team = is_hull(type) ? tables.teams(type)[index] : Team::White,
                             .health = is_hull(type) ? tables.health(id) : Health{1}};
    tables.with_rows(type, [&](auto rows) { result.row = rows[index].index(); });
    auto const& shared{tables.shared};
    if (type == EntityType::Fighter || type == EntityType::Missile) {
        auto const row{type == EntityType::Fighter
                           ? shared.fighter_lookup.const_view().motion()[index]
                           : shared.missile_lookup.const_view().motion()[index]};
        result.velocity = shared.motion.const_view().view_velocities().resolve()[row.index()];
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
        if (!player || player->unique_entity_id != id || !player->is_alive()) {
            return {};
        }
        auto const& state{player->physical_state()};
        return EntityObservation{Vector3f{state.transform.location},
                                 Vector3f{state.velocity},
                                 player->team,
                                 player->health().health,
                                 0};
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

inline auto observe_entity_row(LevelSim const& source, EntityId const id) -> std::uint32_t {
    auto const entity{observe_entity(source, id)};
    return entity ? entity->row : invalid_entity_row;
}
} // namespace ioj::sim
