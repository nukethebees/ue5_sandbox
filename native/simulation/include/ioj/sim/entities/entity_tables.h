#pragma once

#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/simulation_tables.h>
#include <ioj/sim/tasks/executor_table.h>

namespace ioj::sim {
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
