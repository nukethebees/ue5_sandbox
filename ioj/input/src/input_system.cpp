#include <ioj/input/input_system.h>

#include <ioj/enum_traits.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/observer_speed.h>
#include <ioj/input/physical/physical_input_batch.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace ioj {
namespace game_input_tables {
struct GamepadAxisKeys {
    PhysicalKey axis;
    PhysicalKey positive;
    PhysicalKey negative{PhysicalKey::Unbound};
};
constexpr std::array gamepad_axes{
    GamepadAxisKeys{PhysicalKey::GamepadLeftX,
                    PhysicalKey::GamepadLeftStickRight,
                    PhysicalKey::GamepadLeftStickLeft},
    GamepadAxisKeys{PhysicalKey::GamepadLeftY,
                    PhysicalKey::GamepadLeftStickUp,
                    PhysicalKey::GamepadLeftStickDown},
    GamepadAxisKeys{PhysicalKey::GamepadRightX,
                    PhysicalKey::GamepadRightStickRight,
                    PhysicalKey::GamepadRightStickLeft},
    GamepadAxisKeys{PhysicalKey::GamepadRightY,
                    PhysicalKey::GamepadRightStickUp,
                    PhysicalKey::GamepadRightStickDown},
    GamepadAxisKeys{PhysicalKey::GamepadLeftTriggerAxis, PhysicalKey::GamepadLeftTrigger},
    GamepadAxisKeys{PhysicalKey::GamepadRightTriggerAxis, PhysicalKey::GamepadRightTrigger},
};

}

namespace {
auto observer_action(PhysicalKey key) -> std::optional<DigitalAction> {
    switch (key) {
        case PhysicalKey::P:
            return DigitalAction::ToggleSimulationPause;
        case PhysicalKey::L:
            return DigitalAction::ToggleCameraLock;
        case PhysicalKey::D:
            return DigitalAction::ObserverRight;
        case PhysicalKey::A:
            return DigitalAction::ObserverLeft;
        case PhysicalKey::W:
            return DigitalAction::ObserverForward;
        case PhysicalKey::S:
            return DigitalAction::ObserverBackward;
        case PhysicalKey::E:
            return DigitalAction::ObserverUp;
        case PhysicalKey::Q:
            return DigitalAction::ObserverDown;
        case PhysicalKey::LeftShift:
            return DigitalAction::ObserverFast;
        case PhysicalKey::RightMouseButton:
            return DigitalAction::ObserverToggleLook;
        default:
            return {};
    }
}

}

InputSystem::InputSystem(ControlsSettings const& controls, ObserverSettings observer_settings)
    : controls_{controls}
    , observer_settings_{observer_settings}
    , observer_{.speed = initial_observer_speed(observer_settings)} {
    flight_.reset(state_);
}
auto InputSystem::window_input_mode() const -> WindowInputMode {
    using enum WindowInputMode;
    switch (context_) {
        case InputContext::Gameplay:
            return RelativeMouse;
        case InputContext::Observer:
            return observer_.look == ObserverLookMode::Camera ? RelativeMouse : Pointer;
        case InputContext::Inactive:
            return Pointer;
    }
    std::unreachable();
}

auto level_abort_requested(PhysicalInputSystem const& devices) -> bool {
    auto const& buttons{devices.events().buttons};
    auto const count{buttons.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (buttons.keys()[i] != PhysicalKey::End || buttons.states()[i] != ButtonState::Pressed) {
            continue;
        }

        auto const modifiers{buttons.modifiers()[i]};
        if (modifiers.left_shift() || modifiers.right_shift()) {
            return devices.focused();
        }
    }

    return false;
}

auto InputSystem::poll(PhysicalInputSystem& devices) -> WindowInputEvents {
    state_.begin_frame();
    commands_.clear();
    return devices.poll();
}
void InputSystem::map_pending_events(PhysicalInputSystem& devices) {
    map_events(devices, devices.events());
}
void InputSystem::release_context() {
    flight_.reset(state_);
    for (auto action : EnumTraits<DigitalAction>::values) {
        state_.button(action, ButtonState::Released);
    }
    observer_.look = ObserverLookMode::Pointer;
    state_.axes_2d[Axis2dAction::ObserverLookDelta] = {};
}
void InputSystem::synchronize(PhysicalInputSystem& devices, InputContext context) {
    if (context != context_) {
        release_context();
        context_ = context;
        refresh_bindings(devices);
    }
    devices.set_window_modes(window_input_mode());
}
void InputSystem::refresh_bindings(PhysicalInputSystem& devices) {
    flight_.reset(state_);

    auto& physical{devices.state()};
    if (context_ == InputContext::Gameplay && physical.focus == WindowFocus::Gained) {
        for (auto key : physical.held()) {
            flight_.axis(state_, key, 1.f, controls_);
        }
        for (std::size_t i{}; i < game_input_tables::gamepad_axes.size(); ++i) {
            flight_.axis(state_,
                         game_input_tables::gamepad_axes[i].axis,
                         physical.gamepad_axes[i],
                         controls_);
        }
    }
}
void InputSystem::button(PhysicalKey key, ButtonState edge) {
    auto const first{state_.transitions.size()};
    if (context_ == InputContext::Gameplay || is_pause_button(controls_.bindings, key)) {
        flight_.button(state_, key, edge, controls_, context_);
    } else if (context_ == InputContext::Observer) {
        if (auto action{observer_action(key)}) {
            state_.button(*action, edge);
        }
    }
    if (edge == ButtonState::Released) {
        return;
    }

    for (auto const transition : std::span{state_.transitions}.subspan(first)) {
        switch (transition.action) {
            case DigitalAction::Pause:
            case DigitalAction::ToggleSimulationPause:
                commands_.push_back(host::PlayerAction::ToggleSimulationPause);
                break;
            case DigitalAction::ToggleCameraLock:
                commands_.push_back(host::PlayerAction::ToggleCameraLock);
                break;
            case DigitalAction::ObserverToggleLook:
                if (!observer_.movement_locked) {
                    observer_.look = observer_.look == ObserverLookMode::Pointer
                                       ? ObserverLookMode::Camera
                                       : ObserverLookMode::Pointer;
                }
                break;
            default:
                break;
        }
    }
}
void InputSystem::map_events(PhysicalInputSystem& devices, PhysicalInputBatch const& events) {
    auto const previous_cursor_input{cursor_input_};
    auto const button_keys{events.buttons.keys()};
    auto const button_modifiers{events.buttons.modifiers()};
    auto const button_states{events.buttons.states()};
    auto const axis_keys{events.axes.keys()};
    auto const axis_positions{events.axes.positions()};
    auto const motion_deltas{events.motions.deltas()};
    auto const wheel_steps{events.wheels.steps()};

    for (auto const [kind, row] : events.order) {
        switch (kind) {
            case PhysicalEventKind::Button:
                apply_button(devices, button_keys[row], button_modifiers[row], button_states[row]);
                break;
            case PhysicalEventKind::Axis:
                apply_axis(devices, axis_keys[row], axis_positions[row]);
                break;
            case PhysicalEventKind::PointerMotion:
                apply_motion(devices, motion_deltas[row]);
                break;
            case PhysicalEventKind::Wheel:
                apply_wheel(devices, wheel_steps[row]);
                break;
            case PhysicalEventKind::FocusGained:
                apply_focus(devices, WindowFocus::Gained);
                break;
            case PhysicalEventKind::FocusLost:
                apply_focus(devices, WindowFocus::Lost);
                break;
            case PhysicalEventKind::Disconnect:
                apply_disconnect(devices);
                break;
        }
    }

    if (cursor_input_ != previous_cursor_input) {
        devices.set_cursor_visible(cursor_input_ == CursorInput::Pointer);
    }
}
void InputSystem::apply_button(PhysicalInputSystem& devices,
                               PhysicalKey key,
                               host::Modifiers modifiers,
                               ButtonState state) {
    auto& physical{devices.state()};
    if (state == ButtonState::Pressed && physical.focus == WindowFocus::Gained &&
        (key == PhysicalKey::Enter || key == PhysicalKey::NumPadEnter) &&
        (modifiers.left_alt() || modifiers.right_alt())) {
        commands_.push_back(host::PlayerAction::ToggleFullscreen);
        return;
    }
    if (!physical.track_button(key, state) || physical.focus == WindowFocus::Lost) {
        return;
    }
    if (is_gamepad_control(key) && state == ButtonState::Pressed) {
        cursor_input_ = CursorInput::Gamepad;
    } else if (!is_gamepad_control(key) && !is_keyboard_key(key)) {
        cursor_input_ = CursorInput::Pointer;
    }
    button(key, state);
}
void InputSystem::apply_motion(PhysicalInputSystem& devices, Vector2f delta) {
    auto& physical{devices.state()};
    if (physical.focus == WindowFocus::Lost) {
        return;
    }
    if (delta.x() != 0.f || delta.y() != 0.f) {
        cursor_input_ = CursorInput::Pointer;
    }

    if (context_ == InputContext::Gameplay) {
        flight_.pointer(state_, delta, controls_);
    } else if (observer_.look == ObserverLookMode::Camera) {
        auto& look{state_.axes_2d[Axis2dAction::ObserverLookDelta]};
        look.x() += delta.x();
        look.y() -= delta.y();
    }
}
void InputSystem::apply_wheel(PhysicalInputSystem& devices, float steps) {
    auto& physical{devices.state()};
    if (physical.focus == WindowFocus::Lost) {
        return;
    }
    if (steps != 0.f) {
        cursor_input_ = CursorInput::Pointer;
    }

    if (context_ == InputContext::Observer) {
        auto const step{observer_settings_.speed_step.get()};
        observer_.speed =
            std::clamp(observer_.speed + steps * step, step, observer_settings_.max_speed.get());
    } else if (context_ == InputContext::Gameplay && steps != 0.f) {
        auto const key{steps > 0.f ? PhysicalKey::MouseScrollUp : PhysicalKey::MouseScrollDown};
        button(key, ButtonState::Pressed);
        button(key, ButtonState::Released);
    }
}
void InputSystem::apply_axis(PhysicalInputSystem& devices, PhysicalKey key, float position) {
    auto const axis{std::ranges::find(
        game_input_tables::gamepad_axes, key, &game_input_tables::GamepadAxisKeys::axis)};
    assert(axis != game_input_tables::gamepad_axes.end());
    auto const sample{position};

    auto& physical{devices.state()};
    physical.gamepad_axes[axis - game_input_tables::gamepad_axes.begin()] = sample;
    auto const edge{physical.axis_edge(axis->axis, std::abs(sample))};
    auto const focused{physical.focus == WindowFocus::Gained};
    if (focused && edge == ButtonState::Pressed) {
        cursor_input_ = CursorInput::Gamepad;
    }

    if (focused && context_ == InputContext::Gameplay) {
        if (edge) {
            flight_.button(state_, key, *edge, controls_, context_);
        }
        flight_.axis(state_, key, sample, controls_);
    }
    auto direction = [&](PhysicalKey key, float position) {
        if (key != PhysicalKey::Unbound) {
            if (auto change{physical.axis_edge(key, position)}; change && focused) {
                button(key, *change);
            }
        }
    };
    if (sample >= 0.f) {
        direction(axis->negative, -sample);
        direction(axis->positive, sample);
    } else {
        direction(axis->positive, sample);
        direction(axis->negative, -sample);
    }
}
void InputSystem::apply_disconnect(PhysicalInputSystem& devices) {
    auto& physical{devices.state()};
    cursor_input_ = CursorInput::Pointer;
    for (std::size_t i{}; i < game_input_tables::gamepad_axes.size(); ++i) {
        if (physical.gamepad_axes[i] != 0.f) {
            apply_axis(devices, game_input_tables::gamepad_axes[i].axis, 0.f);
        }
    }
    for (auto key : physical.held()) {
        if (physical.focus == WindowFocus::Gained && is_gamepad_control(key)) {
            button(key, ButtonState::Released);
        }
    }
    physical.release_gamepad();
}
void InputSystem::apply_focus(PhysicalInputSystem& devices, WindowFocus focus) {
    auto& physical{devices.state()};
    if (std::exchange(physical.focus, focus) == focus) {
        return;
    }
    if (focus == WindowFocus::Gained) {
        refresh_bindings(devices);
        return;
    }

    cursor_input_ = CursorInput::Pointer;
    release_context();
}
auto InputSystem::observer_input() const -> ObserverInput {
    assert(context_ == InputContext::Observer);
    auto const& held{state_.held};
    auto const look{state_.axes_2d[Axis2dAction::ObserverLookDelta]};
    auto const speed{std::min(observer_.speed * (held.observer_fast() ? 4.f : 1.f),
                              observer_settings_.max_speed.get())};
    if (observer_.movement_locked) {
        return {.speed = speed};
    }

    return {float(held.observer_right() - held.observer_left()),
            float(held.observer_forward() - held.observer_backward()),
            float(held.observer_up() - held.observer_down()),
            look.x() * 0.1f,
            look.y() * 0.1f,
            speed};
}
void InputSystem::set_camera_lock(bool locked) {
    observer_.movement_locked = locked;
    if (locked) {
        observer_.look = ObserverLookMode::Pointer;
        state_.axes_2d[Axis2dAction::ObserverLookDelta] = {};
    }
}
void InputSystem::toggle_camera_lock() {
    set_camera_lock(!observer_.movement_locked);
}
auto InputSystem::ship_input() -> sim::player::PlayerInputFrame {
    using enum sim::player::PlayerInputKind;
    ship_events_.clear();
    for (auto const [action, edge] : state_.transitions) {
        auto const down{edge == ButtonState::Pressed};
        switch (action) {
            case DigitalAction::Fire:
                ship_events_.push_back(down ? FirePressed : FireReleased);
                break;
            case DigitalAction::FireSecondary:
                if (down) {
                    ship_events_.push_back(FireSecondaryPressed);
                }
                break;
            case DigitalAction::Brake:
                ship_events_.push_back(down ? BrakePressed : BrakeReleased);
                break;
            case DigitalAction::EmergencyBrake:
                ship_events_.push_back(down ? EmergencyBrakePressed : EmergencyBrakeReleased);
                break;
            case DigitalAction::Boost:
                ship_events_.push_back(down ? BoostPressed : BoostReleased);
                break;
            default:
                break;
        }
    }
    auto const turn{state_.axes_2d[Axis2dAction::FlightTurn]};
    return {ship_events_, turn.y(), turn.x(), state_.axes_1d[Axis1dAction::Accelerate]};
}
}
