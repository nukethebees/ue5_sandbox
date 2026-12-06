#include <ioj/sim/entities/entity_ledger.h>

#include <ioj/diagnostics.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/entities/unowned_entity_team.h>
#include <ioj/sim/tasks/kill_points.h>
#include <ioj/team_relationships.h>

#include <cassert>
#include <format>
#include <ranges>

namespace ioj::sim {
EntityLedger::EntityLedger(std::pmr::memory_resource& memory)
    : history_{memory}
    , combat_kills_{&memory} {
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
template <typename Teams, typename Healths>
void EntityLedger::record_spawns_impl(EntityType const type,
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
    auto const history_teams{history.teams()};
    auto const life_states{history.life_state()};

    for (std::size_t index{}; index < count; ++index) {
        auto const alive{is_alive(healths[index])};
        auto const id{EntityId{issued++, type}};
        ids[index] = id;
        history_teams[index] = teams[index];
        life_states[index] = alive ? LifeState::Alive : LifeState::Unknown;
        statistics_.record_spawn(teams[index], type, alive);
    }
}
void EntityLedger::record_spawns(EntityType const type,
                                 std::span<Team const> const teams,
                                 std::span<Health const> const healths,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(type, teams, healths, ids);
}
void EntityLedger::record_spawns(EntityType const type,
                                 std::span<Team const> const teams,
                                 Health const health,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(type, teams, std::views::repeat(health, ids.size()), ids);
}
void EntityLedger::record_spawns(EntityType const type,
                                 Team const team,
                                 Health const health,
                                 std::span<EntityId> const ids) {
    record_spawns_impl(
        type, std::views::repeat(team, ids.size()), std::views::repeat(health, ids.size()), ids);
}
void EntityLedger::record_unowned_spawns(EntityType type, std::span<EntityId> ids) {
    assert(is_unowned(type));
    record_spawns(type, unowned_entity_team, Health{1}, ids);
}
void EntityLedger::record_hull_damage(EntityId victim,
                                      EntityId instigator,
                                      Health loss,
                                      Health maximum,
                                      TeamRelationships const& relationships) {
    assert(loss.value() > 0 && maximum.value() > 0);
    if (!instigator.is_valid() || is_unowned(instigator.entity_type()) ||
        is_unowned(victim.entity_type())) {
        return;
    }

    auto const teams{history_.const_view().teams()};
    auto const victim_team{teams[require_history_index(victim)]};
    auto const attacker_team{teams[require_history_index(instigator)]};
    if (victim_team != attacker_team && relationships.hostile(victim_team, attacker_team)) {
        auto const points{tasks::aggression_points_per_kill_point *
                          tasks::kill_points[victim.entity_type()]};
        damage_aggression_totals_[victim_team, attacker_team] +=
            points * loss.value() / maximum.value();
    }
}
void EntityLedger::record_deaths(EntityDeathInfo::CompactConstView const deaths,
                                 SimTick const tick) {
    auto const count{deaths.num()};
    auto const victims{deaths.victims()};
    auto const killers{deaths.killers()};
    auto const reasons{deaths.reasons()};
    auto const locations{deaths.locations()};
    auto const history{history_.view()};
    auto const teams{history.teams()};
    auto const life_states{history.life_state()};
    auto const death_ticks{history.death_ticks()};
    auto const death_locations{history.death_locations()};
    auto const kills{history.kills()};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const victim{victims[index]};
        auto const row{require_history_index(victim)};
        auto const team{teams[row]};
        auto const alive{life_states[row] == LifeState::Alive};
        statistics_.record_death(team, victim.entity_type(), alive);
        life_states[row] = static_cast<LifeState>(reasons[index]);
        death_ticks[row] = tick;
        death_locations[row] = locations[index];
        auto const killer{killers[index]};
        if (!killer.is_valid() || is_unowned(victim.entity_type()) ||
            is_unowned(killer.entity_type())) {
            continue;
        }
        auto const killer_row{require_history_index(killer)};
        ++kills[killer_row];
        statistics_.record_kill(teams[killer_row]);

        if (alive && reasons[index] == DeathReason::Combat) {
            combat_kills_.push_back({killer, victim});
        }
    }
}

auto EntityLedger::kills(EntityId const id) const -> KillCount {
    return history_.const_view().kills()[require_history_index(id)];
}
}
