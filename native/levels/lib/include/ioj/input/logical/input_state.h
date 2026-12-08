#pragma once

#include <ioj/enum_array.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/vector.h>

#include <memory_resource>
#include <vector>

namespace ioj {
struct ActionTransition {
    DigitalAction action;
    ButtonState state;
};

struct LogicalInputState {
    explicit LogicalInputState(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : transitions{&memory} {}

    void button(DigitalAction action, ButtonState edge);
    void begin_frame();

    std::pmr::vector<ActionTransition> transitions;
    Vector2d pointer_steering{};
    EnumArray<Vector2f, Axis2DAction> axes_2d;
    EnumArray<float, Axis1DAction> axes_1d;
    DigitalActions held;
};
}
