#include "app/input/physical/physical_input_state.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <vector>

namespace ioj {
auto PhysicalInputState::track_button(PhysicalKey key, ButtonState edge, bool repeat) -> bool {
    if (repeat) {
        assert(edge == ButtonState::Pressed);
        return std::ranges::contains(held, key);
    }
    if (edge == ButtonState::Released) {
        return std::erase(held, key) != 0;
    }

    if (edge == ButtonState::Pressed && !std::ranges::contains(held, key)) {
        held.push_back(key);
        return true;
    }
    return false;
}
auto PhysicalInputState::axis_edge(PhysicalKey key, float magnitude) -> std::optional<ButtonState> {
    auto const was_held{std::ranges::contains(held, key)};
    auto const active{was_held ? magnitude > 0.40f : magnitude >= 0.50f};
    if (was_held == active) {
        return {};
    }
    auto const edge{active ? ButtonState::Pressed : ButtonState::Released};
    track_button(key, edge);
    return edge;
}
}
