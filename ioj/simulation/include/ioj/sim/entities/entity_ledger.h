#pragma once
#include <ioj/enum_array.h>
#include <ioj/kill_count.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/combat_statistics.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_history.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/sim_tick.h>

#include <cstdint>
#include <span>

namespace ioj::sim {
class TeamTable;

// Record lifetime identities. Accumulate combat history.
class EntityLedger {
  public:
    EntityLedger();

    void record_spawns(EntityType type, std::span<EntityId> ids);
    // Supply one team per output ID or a single team for the batch.
    void record_spawns(TeamTable& teams,
                       EntityType type,
                       std::span<Team const> initial_teams,
                       std::span<EntityId> ids);
    void record_spawns(TeamTable& teams, EntityType type, Team team, std::span<EntityId> ids);
    void record_death(TeamTable const& teams,
                      EntityId victim,
                      EntityId killer,
                      Vector3f location,
                      SimTick tick,
                      EntityDeathInfo& deaths);

    auto history(EntityType type) const noexcept -> EntityHistory::View<true> {
        return history_[type].view();
    }
    auto is_valid_unique_id(EntityId id) const noexcept -> bool {
        return id.is_valid() && id.index() < issued_counts_[id.entity_type()];
    }
    auto issued_counts() const noexcept -> EntityTypeSizes const& { return issued_counts_; }
    auto life_state(EntityId id) const -> LifeState;
    auto kills(EntityId id) const -> KillCount;
    auto count_alive() const noexcept -> std::int32_t { return statistics_.alive_count(); }
    auto count_alive_per_team_and_type() const noexcept -> EntityCounts const& {
        return statistics_.count_alive_per_team_and_type();
    }
    auto count_kills(Team team) const noexcept -> KillCount { return statistics_.kill_count(team); }
  private:
    template <typename Teams>
    void record_spawns_impl(TeamTable& teams,
                            EntityType type,
                            Teams initial_teams,
                            std::span<EntityId> ids);
    void require_issued(EntityId id) const;
    void append_history(EntityType type, std::uint32_t count);

    // Each type retains one row per issued ordinal, including retired entities.
    EnumArray<EntityHistory, EntityType> history_;
    EntityTypeSizes issued_counts_{};
    CombatStatistics statistics_;
};
}
