#pragma once
#include <ioj/sim/player/player_event_kind.h>
#include <ioj/sim/player/player_input_frame.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim::player {
struct PlayerInputEvents {
    explicit PlayerInputEvents(std::pmr::memory_resource& memory)
        : events_{&memory} {}

    auto view() const -> PlayerInputFrame { return {events_, pitch_, yaw_, accelerator_}; }
    void clear_events() { events_.clear(); }

    void append_frame(PlayerInputFrame const input) {
        events_.insert(events_.end(), input.events.begin(), input.events.end());

        pitch_ = input.pitch;
        yaw_ = input.yaw;
        accelerator_ = input.accelerator;
    }

  private:
    std::pmr::vector<PlayerInputKind> events_;
    float pitch_{};
    float yaw_{};
    float accelerator_{};
};
using PlayerEvents = std::pmr::vector<PlayerEventKind>;
}
