#pragma once
#include <ioj/sim/player/player_event_kind.h>
#include <ioj/sim/player/player_input_frame.h>
#include <ioj/sim/player/player_input_kind.h>

#include <cstddef>
#include <memory_resource>
#include <utility>
#include <vector>

namespace ioj::sim::player {
struct PlayerInputEvents {
    explicit PlayerInputEvents(std::pmr::memory_resource& memory)
        : events_{&memory} {}

    auto view() const -> PlayerInputFrame { return {events_, pitch_, yaw_, accelerator_}; }
    void clear_events() { events_.clear(); }
    // Preparation commits missile launches before Thinking consumes the remaining input.
    auto take_missile_presses() -> std::size_t { return std::exchange(missile_presses_, 0); }

    void append_frame(PlayerInputFrame const input) {
        for (auto const event : input.events) {
            if (event == PlayerInputKind::MissilePressed) {
                ++missile_presses_;
            } else {
                events_.push_back(event);
            }
        }

        pitch_ = input.pitch;
        yaw_ = input.yaw;
        accelerator_ = input.accelerator;
    }

  private:
    std::pmr::vector<PlayerInputKind> events_;
    std::size_t missile_presses_{};
    float pitch_{};
    float yaw_{};
    float accelerator_{};
};
using PlayerEvents = std::pmr::vector<PlayerEventKind>;
}
