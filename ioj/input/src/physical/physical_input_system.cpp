#include <ioj/input/physical/physical_input_system.h>

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>

#include <array>
#include <cstddef>
#include <utility>

namespace ioj {
namespace {
auto pad_button(std::size_t button) -> PhysicalKey {
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH:
            return PhysicalKey::GamepadFaceButtonBottom;
        case SDL_GAMEPAD_BUTTON_EAST:
            return PhysicalKey::GamepadFaceButtonRight;
        case SDL_GAMEPAD_BUTTON_NORTH:
            return PhysicalKey::GamepadFaceButtonTop;
        case SDL_GAMEPAD_BUTTON_WEST:
            return PhysicalKey::GamepadFaceButtonLeft;
        case SDL_GAMEPAD_BUTTON_BACK:
            return PhysicalKey::GamepadSpecialLeft;
        case SDL_GAMEPAD_BUTTON_START:
            return PhysicalKey::GamepadSpecialRight;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK:
            return PhysicalKey::GamepadLeftThumbstick;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
            return PhysicalKey::GamepadRightThumbstick;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            return PhysicalKey::GamepadLeftShoulder;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            return PhysicalKey::GamepadRightShoulder;
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            return PhysicalKey::GamepadDPadUp;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            return PhysicalKey::GamepadDPadDown;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            return PhysicalKey::GamepadDPadLeft;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            return PhysicalKey::GamepadDPadRight;
        default:
            return {};
    }
}
auto mouse_key(Uint8 button) -> PhysicalKey {
    switch (button) {
        case SDL_BUTTON_LEFT:
            return PhysicalKey::LeftMouseButton;
        case SDL_BUTTON_RIGHT:
            return PhysicalKey::RightMouseButton;
        case SDL_BUTTON_MIDDLE:
            return PhysicalKey::MiddleMouseButton;
        case SDL_BUTTON_X1:
            return PhysicalKey::ThumbMouseButton;
        case SDL_BUTTON_X2:
            return PhysicalKey::ThumbMouseButton2;
        default:
            return {};
    }
}
auto modifiers(SDL_Keymod mod) -> host::Modifiers {
    return host::Modifiers{bool(mod & SDL_KMOD_LSHIFT),
                           bool(mod & SDL_KMOD_RSHIFT),
                           bool(mod & SDL_KMOD_LCTRL),
                           bool(mod & SDL_KMOD_RCTRL),
                           bool(mod & SDL_KMOD_LALT),
                           bool(mod & SDL_KMOD_RALT),
                           bool(mod & SDL_KMOD_LGUI),
                           bool(mod & SDL_KMOD_RGUI),
                           bool(mod & SDL_KMOD_CAPS)};
}
auto axis_value(SDL_GamepadAxis axis, Sint16 sample) -> float {
    auto const value{sample / (sample < 0 ? 32768.f : 32767.f)};
    return axis == SDL_GAMEPAD_AXIS_LEFTY || axis == SDL_GAMEPAD_AXIS_RIGHTY ? -value : value;
}
constexpr std::array<PhysicalKey, SDL_GAMEPAD_AXIS_COUNT> axis_keys{
    PhysicalKey::GamepadLeftX,
    PhysicalKey::GamepadLeftY,
    PhysicalKey::GamepadRightX,
    PhysicalKey::GamepadRightY,
    PhysicalKey::GamepadLeftTriggerAxis,
    PhysicalKey::GamepadRightTriggerAxis,
};

}

PhysicalInputSystem::PhysicalInputSystem(SDL_Window& window) {
    state_.focus = focused(window) ? WindowFocus::Gained : WindowFocus::Lost;
}
PhysicalInputSystem::~PhysicalInputSystem() {
    SDL_CloseGamepad(gamepad_);
}

PhysicalInputSystem::PhysicalInputSystem(PhysicalInputSystem&& other) noexcept
    : events_{std::move(other.events_)}
    , state_{std::move(other.state_)}
    , gamepad_{std::exchange(other.gamepad_, nullptr)} {}

auto PhysicalInputSystem::operator=(PhysicalInputSystem&& other) noexcept -> PhysicalInputSystem& {
    if (this != &other) {
        SDL_CloseGamepad(gamepad_);
        events_ = std::move(other.events_);
        state_ = std::move(other.state_);
        gamepad_ = std::exchange(other.gamepad_, nullptr);
    }
    return *this;
}

auto PhysicalInputSystem::focused(SDL_Window& window) const -> bool {
    return SDL_GetKeyboardFocus() == &window;
}
void PhysicalInputSystem::set_window_modes(SDL_Window& window, WindowInputMode mode) {
    auto const focus{focused(window)};
    auto const relative{focus && mode == WindowInputMode::RelativeMouse};
    if (SDL_GetWindowRelativeMouseMode(&window) != relative) {
        SDL_SetWindowRelativeMouseMode(&window, relative);
    }
}
void PhysicalInputSystem::set_cursor_visible(bool visible) {
    if (visible) {
        SDL_ShowCursor();
    } else {
        SDL_HideCursor();
    }
}
// Poll and decode SDL's tagged event union.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#pragma clang diagnostic ignored "-Wioj-union-access"
#endif
auto PhysicalInputSystem::poll(SDL_Window& window) -> WindowInputEvents {
    events_.clear();
    WindowInputEvents window_events;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_EVENT_QUIT:
                window_events.set_close_requested(true);
                break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                if (SDL_GetWindowFromEvent(&event) == &window) {
                    window_events.set_close_requested(true);
                }
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                window_events.set_viewport_changed(true);
                break;
            default:
                collect(window, event);
                break;
        }
    }
    return window_events;
}
void PhysicalInputSystem::collect(SDL_Window& window, SDL_Event const& event) {
    using enum ButtonState;
    if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        bool const removed{gamepad_ && event.type == SDL_EVENT_GAMEPAD_REMOVED &&
                           SDL_GetGamepadID(gamepad_) == event.gdevice.which};
        if (removed) {
            SDL_CloseGamepad(gamepad_);
            gamepad_ = nullptr;
        }
        if (!gamepad_) {
            int count{};
            auto* const devices{SDL_GetGamepads(&count)};
            for (int i{}; i < count && !gamepad_; ++i) {
                gamepad_ = SDL_OpenGamepad(devices[i]);
            }
            SDL_free(devices);
        }

        if (removed) {
            events_.order.push_back({PhysicalEventKind::Disconnect, 0});
        }
        return;
    }
    auto const* target{SDL_GetWindowFromEvent(&event)};
    if (target && target != &window) {
        return;
    }
    switch (event.type) {
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            events_.order.push_back({PhysicalEventKind::FocusLost, 0});
            return;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            events_.order.push_back({PhysicalEventKind::FocusGained, 0});
            return;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            auto const key{static_cast<PhysicalKey>(event.key.scancode)};
            if (!event.key.repeat && is_keyboard_key(key)) {
                events_.button(key, modifiers(event.key.mod), event.key.down ? Pressed : Released);
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            auto const& button{event.button};
            auto const code{mouse_key(button.button)};
            if (code != PhysicalKey::Unbound) {
                events_.button(code, {}, button.down ? Pressed : Released);
            }
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            events_.motion({event.motion.xrel, event.motion.yrel});
            return;
        case SDL_EVENT_MOUSE_WHEEL:
            events_.wheel(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y
                                                                          : event.wheel.y);
            return;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (gamepad_ && SDL_GetGamepadID(gamepad_) == event.gbutton.which) {
                auto const code{pad_button(event.gbutton.button)};
                if (code != PhysicalKey::Unbound) {
                    events_.button(code, {}, event.gbutton.down ? Pressed : Released);
                }
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (gamepad_ && SDL_GetGamepadID(gamepad_) == event.gaxis.which) {
                auto const axis{event.gaxis.axis};
                events_.axis(axis_keys[axis],
                             axis_value(static_cast<SDL_GamepadAxis>(axis), event.gaxis.value));
            }
            break;
        default:
            break;
    }
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
