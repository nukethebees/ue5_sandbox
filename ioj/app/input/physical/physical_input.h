#pragma once

#include <ioj/input/physical/button_state.h>
#include <ioj/input/physical/modifiers.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/vector.h>

#include <array>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <string>
#include <vector>

namespace ioj {
struct PhysicalInputState {
    explicit PhysicalInputState(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : held{&memory} {}

    auto track_button(PhysicalKey key, ButtonState edge, bool repeat = false) -> bool;
    auto axis_edge(PhysicalKey key, float magnitude) -> std::optional<ButtonState>;

    std::pmr::vector<PhysicalKey> held;
    std::array<float, 6> gamepad_axes{};
    host::Modifiers modifiers{};
    WindowFocus focus{WindowFocus::Gained};
};

}
