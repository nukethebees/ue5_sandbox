#pragma once

#include <ioj/sim/expressions/detail/timer_state.h>
#include <ioj/sim/expressions/timer_handle.h>
#include <ioj/sim/expressions/timer_ticks.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <span>

namespace ioj::sim {
// Track level countdowns in simulation ticks.
class Timers {
  public:
    auto add() noexcept -> TimerHandle;
    auto add(TimerTicks duration) noexcept -> TimerHandle;
    void add(std::span<TimerHandle> handles) noexcept;
    void start(TimerHandle handle, TimerTicks duration) noexcept;
    void tick(TimerTicks ticks) noexcept;
    auto elapsed(TimerHandle handle) const noexcept -> bool;

  private:
    auto is_valid(TimerHandle handle) const noexcept -> bool;

    VirtualArray<detail::TimerState> states_;

    VirtualArray<TimerTicks> remaining_ticks_;
    VirtualArray<TimerHandle> owners_;
};
}
