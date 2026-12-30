#pragma once

#include <ioj/enum_array.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/vector.h>
#include <ioj/virtual_array.h>

namespace ioj {
struct ActionTransition {
    DigitalAction action;
    ButtonState state;
};

struct LogicalInputState {
    void button(DigitalAction action, ButtonState edge);
    void begin_frame();

    VirtualArray<ActionTransition> transitions;
    Vector2f pointer_steering{};
    EnumArray<Vector2f, Axis2dAction> axes_2d;
    EnumArray<float, Axis1dAction> axes_1d;
    DigitalActions held;
};
}
