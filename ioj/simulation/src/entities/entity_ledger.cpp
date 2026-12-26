#include <ioj/sim/entities/entity_ledger.h>

#include <ioj/diagnostics.h>
#include <ioj/enum_traits.h>
#include <ioj/require.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/team_table.h>

#include <algorithm>
#include <cassert>
#include <format>
#include <type_traits>

namespace ioj::sim {
EntityLedger::EntityLedger()
    : history_{make_enum_array<EntityType>([] { return EntityHistory{0}; })} {
    for (auto const type : EnumTraits<EntityType>::values) {
        history_[type] = EntityHistory{entity_lifetime_capacities[type]};
    }
}

void EntityLedger::require_issued(EntityId const id) const {
    if (!is_valid_unique_id(id)) {
        fatal_error(
            std::format("Combat accounting references unknown entity ID {}", id.raw_value()));
    }
}

void EntityLedger::append_history(EntityType type, std::uint32_t count) {
    auto& history{history_[type]};
    assert(history.size() == issued_counts_[type]);
    history.reserve(history.size() + count);
    auto const first{history.unchecked_add_uninitialised(count)};

    std::fill_n(history.kills(first), count, KillCount{});
    std::fill_n(history.life_state(first), count, LifeState::Alive);
    std::fill_n(history.death_ticks(first), count, SimTick{});
    std::fill_n(history.death_locations(first), count, Vector3f{});
}

void EntityLedger::record_spawns(EntityType type, std::span<EntityId> ids) {
    assert(!is_team_agent(type));
    auto& issued{issued_counts_[type]};
    if (ids.size() > entity_lifetime_capacities[type] - issued) {
        fatal_error("Entity lifetime capacity exhausted");
    }

    append_history(type, static_cast<std::uint32_t>(ids.size()));
    for (auto& id : ids) {
        id = EntityId{issued++, type};
    }

    assert(history_[type].size() == issued);
}

template <typename Teams>
void EntityLedger::record_spawns_impl(TeamTable& teams,
                                      EntityType const type,
                                      Teams const initial_teams,
                                      std::span<EntityId> const ids) {
    auto const count{ids.size()};
    if (!is_valid(type)) {
        fatal_error("Cannot allocate an entity ID with an invalid type");
    }

    assert(is_team_agent(type));
    auto& issued{issued_counts_[type]};
    auto const capacity{entity_lifetime_capacities[type]};
    if (count > capacity - issued) {
        fatal_error(std::format("Entity type {} exhausted its level lifetime ID budget ({})",
                                static_cast<unsigned>(type),
                                capacity));
    }

    assert(teams.size(type) == issued);
    if constexpr (std::is_same_v<Teams, Team>) {
        teams.append(type, static_cast<std::uint32_t>(count), initial_teams);
    } else {
        assert(initial_teams.size() == count);
        teams.append(type, initial_teams);
    }

    append_history(type, static_cast<std::uint32_t>(count));
    auto const spawned_teams{teams.values(type).subspan(issued, count)};
    for (std::size_t index{}; index < count; ++index) {
        ids[index] = EntityId{issued++, type};
        statistics_.record_spawn(spawned_teams[index], type);
    }

    assert(teams.size(type) == issued);
    assert(history_[type].size() == issued);
}

void EntityLedger::record_spawns(TeamTable& teams,
                                 EntityType const type,
                                 std::span<Team const> const initial_teams,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(teams, type, initial_teams, ids);
}

void EntityLedger::record_spawns(TeamTable& teams,
                                 EntityType const type,
                                 Team const team,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(teams, type, team, ids);
}

void EntityLedger::record_death(TeamTable const& teams,
                                EntityId const victim,
                                EntityId const killer,
                                Vector3f const location,
                                SimTick const tick,
                                EntityDeathInfo& deaths) {
    require_issued(victim);
    if (killer.is_valid()) {
        require_issued(killer);
    }

    require(deaths.size() < deaths.max_size(), "Death event storage exhausted");
    deaths.reserve(deaths.size() + 1);

    auto const row{victim.index()};
    auto& history{history_[victim.entity_type()]};
    auto const life_states{history.life_state()};
    assert(life_states[row] == LifeState::Alive);

    auto const reason{killer.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
    life_states[row] = static_cast<LifeState>(reason);
    history.death_ticks()[row] = tick;
    history.death_locations()[row] = location;

    if (is_team_agent(victim.entity_type())) {
        statistics_.record_death(teams[victim], victim.entity_type());
    }

    if (killer.is_valid()) {
        ++history_[killer.entity_type()].kills()[killer.index()];
        if (is_team_agent(killer.entity_type())) {
            statistics_.record_kill(teams[killer]);
        }
    }

    auto const event{deaths.unchecked_add_uninitialised(1)};
    deaths.reasons()[event] = reason;
    deaths.victims()[event] = victim;
    deaths.killers()[event] = killer;
    deaths.locations()[event] = location;
}

auto EntityLedger::life_state(EntityId const id) const -> LifeState {
    require_issued(id);
    return history_[id.entity_type()].life_state()[id.index()];
}

auto EntityLedger::kills(EntityId const id) const -> KillCount {
    require_issued(id);
    return history_[id.entity_type()].kills()[id.index()];
}
}
