#pragma once

#include <ioj/constrained_value.h>
#include <ioj/frequency.h>
#include <ioj/periodic_tick_countdown.h>

#include <limits>

namespace ioj::sim {
using HudUpdateTimers = PeriodicTickCountdown8<2>;

inline constexpr Frequency hud_tick_rate{60.0};

inline constexpr auto hud_update_period_policy{ConstrainedValuePolicy{
    [](float const seconds) constexpr noexcept {
        return seconds > 0.f && seconds * hud_tick_rate.hz() <=
                                    std::numeric_limits<HudUpdateTimers::counter_type>::max();
    },
    "HUD update period must round up to between 1 and 127 ticks"}};

using HudUpdatePeriod = ConstrainedValue<float, hud_update_period_policy>;
}
