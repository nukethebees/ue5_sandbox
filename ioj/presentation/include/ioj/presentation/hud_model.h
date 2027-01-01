#pragma once

#include <ioj/fixed_tick_loop.h>
#include <ioj/presentation/hud_changes.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/levels/hud_settings.h>
#include <ioj/sim/levels/hud_update_period.h>

#include <cstdint>
#include <optional>

namespace ioj::sim {
struct LevelSim;
}

namespace ioj::presentation {
struct PlayerHudData {
    sim::ShipHealth health;
    RigidTransform3f aim_socket;
};

auto sample_player_hud(sim::LevelSim const& simulation) -> std::optional<PlayerHudData>;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
class HudModel {
  public:
    void configure(sim::HudSettings settings) { settings_ = settings; }
    void initialise(sim::EntityCounts const& counts, std::optional<PlayerHudData> const& player);
    void deactivate();
    auto advance(double delta_seconds,
                 sim::EntityCounts const& counts,
                 std::optional<PlayerHudData> const& player) -> HudChanges;
    auto force_sample(sim::EntityCounts const& counts, std::optional<PlayerHudData> const& player)
        -> HudChanges;

    auto active() const -> bool { return update_timers_.num() == 2; }
    auto entity_count_data() const -> sim::EntityCounts const& { return entity_count_data_; }
    auto player_data() const -> std::optional<PlayerHudData> const& { return player_data_; }
  private:
    auto tick(sim::EntityCounts const& counts, std::optional<PlayerHudData> const& player)
        -> HudChanges;

    sim::HudSettings settings_;
    FixedTickLoop tick_loop_{.tick_rate = sim::hud_tick_rate};
    sim::HudUpdateTimers update_timers_;
    sim::EntityCounts entity_count_data_;
    std::optional<PlayerHudData> player_data_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
