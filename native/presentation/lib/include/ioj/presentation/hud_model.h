#pragma once

#include <ioj/fixed_tick_loop.h>
#include <ioj/periodic_tick_countdown.h>
#include <ioj/presentation/hud_changes.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/player_flight_hud_data.h>
#include <ioj/presentation/player_status_hud_data.h>
#include <ioj/presentation/sampled_speed_hud_view.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/levels/hud_settings.h>
#include <ioj/sim/levels/hud_update_period.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace ioj::presentation {
struct PlayerHudData {
    PlayerStatusHudData status;
    PlayerFlightHudData flight;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
class HudModel {
  public:
    void configure(sim::HudSettings settings) { settings_ = settings; }
    auto settings() const -> sim::HudSettings const& { return settings_; }
    void initialise(sim::EntityCounts const& counts, std::optional<PlayerFrame> const& player);
    void deactivate();
    auto advance(double delta_seconds,
                 sim::EntityCounts const& counts,
                 std::optional<PlayerFrame> const& player) -> HudChanges;
    auto tick(PeriodicTickCountdown8::counter_type num_ticks,
              sim::EntityCounts const& counts,
              std::optional<PlayerFrame> const& player) -> HudChanges;
    auto force_sample(sim::EntityCounts const& counts, std::optional<PlayerFrame> const& player)
        -> HudChanges;

    auto active() const -> bool { return update_timers_.periods().size() == 2; }
    auto entity_count_data() const -> sim::EntityCounts const& { return entity_count_data_; }
    auto player_data() const -> std::optional<PlayerHudData> const& { return player_data_; }
    auto seconds_per_tick() const -> float;
  private:
    sim::HudSettings settings_;
    FixedTickLoop tick_loop_{.tick_rate = sim::hud_tick_rate};
    PeriodicTickCountdown8 update_timers_;
    sim::EntityCounts entity_count_data_;
    std::optional<PlayerHudData> player_data_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
