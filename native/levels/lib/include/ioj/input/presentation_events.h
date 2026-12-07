#pragma once

#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/modifiers.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/vector.h>

#include <string>

namespace ioj::host {
struct PauseWidgetEvent {
    PauseWidgetEventKind kind;
    PauseMenuItem item{PauseMenuItem::Resume};
};

struct MenuPointer {
    auto is_left_press() const -> bool {
        return button == PhysicalKey::LeftMouseButton &&
               (action == PointerAction::Down || action == PointerAction::DoubleClick);
    }

    PointerAction action;
    PhysicalKey button;
    float x;
    float y;
    float wheel;
    Modifiers modifiers;
};

struct ViewerMotion {
    float right;
    float forward;
    float up;
    float yaw;
    float pitch;
    float speed;
};

struct MenuKey {
    PhysicalKey key;
    MenuKeyEventKind kind{};
    Modifiers modifiers{};
};
struct MenuText {
    std::string text;
    Modifiers modifiers;
};
struct ViewerStep {
    ViewerMotion motion;
    double seconds;
};

}
