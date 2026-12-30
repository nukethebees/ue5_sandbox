#include "app/input/physical/physical_input_state.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <span>

namespace ioj {
void PhysicalInputState::release_gamepad() {
    auto const keys{std::span{held_}.first(held_count_)};
    held_count_ -= std::ranges::remove_if(keys, is_gamepad_control).size();
}

auto PhysicalInputState::track_button(PhysicalKey key, ButtonState edge, bool repeat) -> bool {
    if (repeat) {
        assert(edge == ButtonState::Pressed);
        return std::ranges::contains(held(), key);
    }
    if (edge == ButtonState::Released) {
        auto const keys{std::span{held_}.first(held_count_)};
        auto const removed{std::ranges::remove(keys, key)};
        held_count_ -= removed.size();
        return !removed.empty();
    }

    if (edge == ButtonState::Pressed && !std::ranges::contains(held(), key)) {
        assert(held_count_ < held_.size());
        held_[held_count_++] = key;
        return true;
    }
    return false;
}
auto PhysicalInputState::axis_edge(PhysicalKey key, float magnitude) -> std::optional<ButtonState> {
    auto const was_held{std::ranges::contains(held(), key)};
    auto const active{was_held ? magnitude > 0.40f : magnitude >= 0.50f};
    if (was_held == active) {
        return {};
    }
    auto const edge{active ? ButtonState::Pressed : ButtonState::Released};
    track_button(key, edge);
    return edge;
}
}
