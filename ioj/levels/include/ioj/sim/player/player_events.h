#pragma once
#include <ioj/sim/player/player_event_kind.h>
#include <ioj/sim/player/player_input_frame.h>
#include <ioj/virtual_array.h>

namespace ioj::sim::player {
struct PlayerInputEvents {
    auto view() const -> PlayerInputFrame { return {events_, pitch_, yaw_, accelerator_}; }
    void clear_events() { events_.clear(); }

    void append_frame(PlayerInputFrame const input) {
        events_.push_back(input.events);

        pitch_ = input.pitch;
        yaw_ = input.yaw;
        accelerator_ = input.accelerator;
    }

  private:
    VirtualArray<PlayerInputKind> events_;
    float pitch_{};
    float yaw_{};
    float accelerator_{};
};
using PlayerEvents = VirtualArray<PlayerEventKind>;
}
