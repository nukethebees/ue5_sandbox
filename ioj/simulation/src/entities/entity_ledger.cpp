#include <ioj/sim/entities/entity_ledger.h>

#include <ioj/diagnostics.h>
#include <ioj/sim/entities/entity_identity_layout.h>

#include <cassert>
#include <format>
#include <ranges>

namespace ioj::sim {
EntityLedger::EntityLedger(std::pmr::memory_resource& memory)
    : history_{memory} {
    history_.set_num(entity_identity_capacity);
}

auto EntityLedger::require_history_index(EntityId const id) const -> HistoryIndex {
    auto const index{history_index(id)};
    if (index == invalid_history_index) {
        fatal_error(
            std::format("Combat accounting references unknown entity ID {}", id.raw_value()));
    }
    return index;
}
void EntityLedger::record_spawns(EntityType type, std::span<EntityId> ids) {
    assert(!is_team_agent(type));
    auto& issued{issued_counts_[type]};
    if (ids.size() > entity_lifetime_capacities[type] - issued) {
        fatal_error("Entity lifetime capacity exhausted");
    }
    auto const states{history_.view().life_state()};
    for (auto& id : ids) {
        id = EntityId{issued++, type};
        states[entity_identity_offsets[type] + id.index()] = LifeState::Alive;
    }
}

template <typename Teams, typename Healths>
void EntityLedger::record_spawns_impl(std::span<Team> team_slots,
                                      EntityType const type,
                                      Teams const& teams,
                                      Healths const& healths,
                                      std::span<EntityId> const ids) {
    auto const count{ids.size()};
    assert(std::ranges::size(teams) == count && std::ranges::size(healths) == count);
    if (!is_valid(type)) {
        fatal_error("Cannot allocate an entity ID with an invalid type");
    }
    auto& issued{issued_counts_[type]};
    auto const capacity{entity_lifetime_capacities[type]};
    if (count > capacity - issued) {
        fatal_error(std::format("Entity type {} exhausted its level lifetime ID budget ({})",
                                static_cast<unsigned>(type),
                                capacity));
    }

    auto const history{
        history_.view(entity_identity_offsets[type] + issued, static_cast<HistoryIndex>(count))};
    auto const life_states{history.life_state()};

    for (std::size_t index{}; index < count; ++index) {
        auto const alive{is_alive(healths[index])};
        auto const id{EntityId{issued++, type}};
        ids[index] = id;
        team_slots[team_agent_index(id)] = teams[index];
        life_states[index] = alive ? LifeState::Alive : LifeState::Unknown;
        statistics_.record_spawn(teams[index], type, alive);
    }
}
void EntityLedger::record_spawns(std::span<Team> team_slots,
                                 EntityType const type,
                                 std::span<Team const> const teams,
                                 std::span<Health const> const healths,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(team_slots, type, teams, healths, ids);
}
void EntityLedger::record_spawns(std::span<Team> team_slots,
                                 EntityType const type,
                                 std::span<Team const> const teams,
                                 Health const health,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(team_slots, type, teams, std::views::repeat(health, ids.size()), ids);
}
void EntityLedger::record_spawns(std::span<Team> team_slots,
                                 EntityType const type,
                                 Team const team,
                                 Health const health,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(team_slots,
                       type,
                       std::views::repeat(team, ids.size()),
                       std::views::repeat(health, ids.size()),
                       ids);
}

void EntityLedger::record_death(std::span<Team const> teams,
                                EntityId const victim,
                                EntityId const killer,
                                Vector3f const location,
                                SimTick const tick,
                                EntityDeathInfo& deaths) {
    auto const row{require_history_index(victim)};
    auto const history{history_.view()};
    auto const life_states{history.life_state()};
    assert(life_states[row] == LifeState::Alive);

    auto const reason{killer.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
    life_states[row] = static_cast<LifeState>(reason);
    history.death_ticks()[row] = tick;
    history.death_locations()[row] = location;

    if (is_team_agent(victim.entity_type())) {
        statistics_.record_death(teams[team_agent_index(victim)], victim.entity_type());
    }

    if (killer.is_valid()) {
        ++history.kills()[require_history_index(killer)];
        if (is_team_agent(killer.entity_type())) {
            statistics_.record_kill(teams[team_agent_index(killer)]);
        }
    }

    deaths.add(reason, victim, killer, location);
}

auto EntityLedger::kills(EntityId const id) const -> KillCount {
    return history_.const_view().kills()[require_history_index(id)];
}
}
