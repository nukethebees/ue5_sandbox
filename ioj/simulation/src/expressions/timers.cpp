#include <ioj/sim/expressions/timers.h>

#include <cassert>
#include <cstdint>

namespace ioj::sim {
auto Timers::add() noexcept -> TimerHandle {
    assert(states_.size() < TimerHandle::invalid_value);
    TimerHandle const handle{states_.size()};
    states_.push_back(detail::TimerState::NotStarted);
    return handle;
}
auto Timers::add(TimerTicks const duration) noexcept -> TimerHandle {
    auto const handle{add()};
    start(handle, duration);
    return handle;
}
void Timers::add(std::span<TimerHandle> const handles) noexcept {
    auto const first{states_.size()};
    assert(handles.size() <= TimerHandle::invalid_value - first);
    auto const count{static_cast<std::uint32_t>(handles.size())};
    static_assert(detail::TimerState{} == detail::TimerState::NotStarted);
    states_.add_defaulted(count);

    for (std::uint32_t index{}; index < count; ++index) {
        handles[index] = TimerHandle{first + index};
    }
}
void Timers::start(TimerHandle const handle, TimerTicks const duration) noexcept {
    assert(is_valid(handle));
    assert(duration >= 0);
    auto& state{states_[handle.index()]};
    if (state != detail::TimerState::NotStarted) {
        return;
    }

    state = detail::TimerState::Started;
    remaining_ticks_.push_back(duration);
    owners_.push_back(handle);
}
void Timers::tick(TimerTicks const ticks) noexcept {
    assert(ticks >= 0);
    for (auto index{owners_.size()}; index-- > 0;) {
        auto& remaining{remaining_ticks_[index]};
        remaining -= ticks;
        if (remaining > 0) {
            continue;
        }

        states_[owners_[index].index()] = detail::TimerState::Finished;
        auto const last{owners_.size() - 1};
        if (index != last) {
            remaining_ticks_[index] = remaining_ticks_[last];
            owners_[index] = owners_[last];
        }
        remaining_ticks_.remove_suffix(1);
        owners_.remove_suffix(1);
    }
}
auto Timers::elapsed(TimerHandle const handle) const noexcept -> bool {
    assert(is_valid(handle));
    return states_[handle.index()] == detail::TimerState::Finished;
}
auto Timers::is_valid(TimerHandle const handle) const noexcept -> bool {
    return handle.is_valid() && handle.index() < states_.size();
}
}
