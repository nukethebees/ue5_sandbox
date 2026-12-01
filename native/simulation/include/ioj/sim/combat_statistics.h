#pragma once
#include "ioj/sim/entities/team_entity_array.h"
#include <ioj/kill_count.h>

#include <cstdint>

namespace ioj::sim {
class CombatStatistics {
  public:
    void reset() noexcept;

    void record_spawn(Team team, EntityType type, bool alive) noexcept;
    void record_death(Team team, EntityType type, bool was_alive) noexcept;
    void record_kill(Team killer_team) noexcept;

    [[nodiscard]] auto alive_count() const noexcept -> std::int32_t;
    [[nodiscard]] auto count_alive_per_team_and_type() const noexcept -> EntityCounts const&;
    [[nodiscard]] auto kill_count(Team team) const noexcept -> KillCount;
  private:
    void adjust_alive_count(Team team, EntityType type, std::int32_t delta) noexcept;

    EntityCounts alive_counts_{};
    TeamArray<KillCount> kill_counts_{};
};
} // namespace ioj::sim
