#include "ioj/sim/combat_statistics.h"

#include <cassert>
#include <numeric>

namespace ioj::sim {

void CombatStatistics::reset() noexcept {
    alive_counts_ = {};
    kill_counts_ = {};
}

void CombatStatistics::record_spawn(Team const team,
                                    EntityType const type,
                                    bool const alive) noexcept {
    if (alive && type != EntityType::Mine) {
        adjust_alive_count(team, type, 1);
    }
}

void CombatStatistics::record_death(Team const team,
                                    EntityType const type,
                                    bool const was_alive) noexcept {
    if (was_alive && type != EntityType::Mine) {
        adjust_alive_count(team, type, -1);
    }
}

void CombatStatistics::record_kill(Team const killer_team) noexcept {
    assert(is_valid(killer_team));

    ++kill_counts_[killer_team];
}

auto CombatStatistics::alive_count() const noexcept -> std::int32_t {
    return std::accumulate(alive_counts_.begin(), alive_counts_.end(), std::int32_t{});
}

auto CombatStatistics::count_alive_per_team_and_type() const noexcept -> EntityCounts const& {
    return alive_counts_;
}

auto CombatStatistics::kill_count(Team const team) const noexcept -> KillCount {
    return kill_counts_[team];
}

void CombatStatistics::adjust_alive_count(Team const team,
                                          EntityType const type,
                                          std::int32_t const delta) noexcept {
    assert(is_valid(team));
    assert(is_valid(type));

    auto& count{alive_counts_[team, type]};
    count += delta;
    assert(count >= 0);
}
} // namespace ioj::sim
