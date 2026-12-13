#pragma once

#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/simulation_tables.h>
#include <ioj/sim/tasks/executor_table.h>

namespace ioj::sim {
namespace live_capacity {
inline constexpr auto fighters{EntityInstanceHandle::index_layout.value_mask + 1U};
inline constexpr auto missiles{entity_lifetime_capacities[EntityType::Missile]};
inline constexpr auto mines{entity_lifetime_capacities[EntityType::Mine]};
inline constexpr auto capitals{entity_lifetime_capacities[EntityType::CapitalShip]};
inline constexpr auto turrets{entity_lifetime_capacities[EntityType::Turret]};
static_assert(FighterRow::is_valid_index(fighters - 1));
static_assert(MissileRow::is_valid_index(missiles - 1));
static_assert(MineRow::is_valid_index(mines - 1));
static_assert(CapitalRow::is_valid_index(capitals - 1));
static_assert(TurretRow::is_valid_index(turrets - 1));
static_assert(MotionRow::is_valid_index(fighters + missiles - 1));
static_assert(StationaryRow::is_valid_index(capitals + turrets + mines - 1));
static_assert(TurningRow::is_valid_index(fighters - 1));
static_assert(FixedRow::is_valid_index(capitals + turrets - 1));
}
// Own shared entity state indexed by stable identity.
struct EntityTables {
    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : shared{memory}
        , lookups{memory}
        , health{memory}
        , executors{memory} {}

    template <EntityType Type>
    void publish(std::span<EntityId const> ids) {
        lookups.for_type(Type).publish_rows(ids, health.const_view<Type>());
    }

    auto team_columns() const {
        EnumArray<std::span<Team const>, EntityType> result;
        result[EntityType::PlayerShip] = shared.player_ship_teams.const_view().teams();
        result[EntityType::Fighter] = shared.fighter_teams.const_view().teams();
        result[EntityType::CapitalShip] = shared.capital_ship_teams.const_view().teams();
        result[EntityType::Turret] = shared.turret_teams.const_view().teams();
        return result;
    }

    SimulationTables shared;
    EntityLookupTables lookups;
    HealthTable health;
    tasks::ExecutorTable executors;
};
}
