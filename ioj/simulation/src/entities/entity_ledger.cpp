#include <ioj/sim/entities/entity_ledger.h>

#include <ioj/diagnostics.h>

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
    auto const assigned{team_slots.subspan(team_agent_layout.offsets[type] + issued, count)};
    auto const life_states{history.life_state()};

    for (std::size_t index{}; index < count; ++index) {
        auto const alive{is_alive(healths[index])};
        auto const id{EntityId{issued++, type}};
        ids[index] = id;
        assigned[index] = teams[index];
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
void EntityLedger::record_deaths(std::span<Team const> teams,
                                 EntityDeathInfo::CompactConstView const deaths,
                                 SimTick const tick) {
    auto const count{deaths.num()};
    auto const victims{deaths.victims()};
    auto const killers{deaths.killers()};
    auto const reasons{deaths.reasons()};
    auto const locations{deaths.locations()};
    auto const history{history_.view()};
    auto const life_states{history.life_state()};
    auto const death_ticks{history.death_ticks()};
    auto const death_locations{history.death_locations()};
    auto const kills{history.kills()};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const victim{victims[index]};
        auto const row{require_history_index(victim)};

        auto const alive{life_states[row] == LifeState::Alive};
        if (is_team_agent(victim.entity_type())) {
            statistics_.record_death(
                teams[team_agent_layout.offsets[victim.entity_type()] + victim.index()],
                victim.entity_type(),
                alive);
        }
        life_states[row] = static_cast<LifeState>(reasons[index]);
        death_ticks[row] = tick;
        death_locations[row] = locations[index];
        auto const killer{killers[index]};
        if (!killer.is_valid()) {
            continue;
        }
        auto const killer_row{require_history_index(killer)};
        ++kills[killer_row];
        if (is_team_agent(killer.entity_type())) {
            statistics_.record_kill(
                teams[team_agent_layout.offsets[killer.entity_type()] + killer.index()]);
        }
    }
}

auto EntityLedger::kills(EntityId const id) const -> KillCount {
    return history_.const_view().kills()[require_history_index(id)];
}
}
