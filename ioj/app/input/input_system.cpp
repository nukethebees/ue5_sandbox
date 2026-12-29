#include "app/input/input_system.h"

#include "app/input/physical/physical_input_batch.h"
#include <ioj/input/input_actions.h>
#include <ioj/input/input_command.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/observer_speed.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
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
auto menu_action(PhysicalKey key, bool shift) -> std::optional<DigitalAction> {
    switch (key) {
        case PhysicalKey::Up:
        case PhysicalKey::GamepadDPadUp:
        case PhysicalKey::GamepadLeftStickUp:
            return DigitalAction::MenuUp;
        case PhysicalKey::Down:
        case PhysicalKey::GamepadDPadDown:
        case PhysicalKey::GamepadLeftStickDown:
            return DigitalAction::MenuDown;
        case PhysicalKey::Left:
        case PhysicalKey::GamepadDPadLeft:
        case PhysicalKey::GamepadLeftStickLeft:
            return DigitalAction::MenuLeft;
        case PhysicalKey::Right:
        case PhysicalKey::GamepadDPadRight:
        case PhysicalKey::GamepadLeftStickRight:
            return DigitalAction::MenuRight;
        case PhysicalKey::Tab:
            return shift ? DigitalAction::MenuPrevious : DigitalAction::MenuNext;
        case PhysicalKey::NumPadEnter:
        case PhysicalKey::Enter:
        case PhysicalKey::SpaceBar:
        case PhysicalKey::GamepadFaceButtonBottom:
            return DigitalAction::MenuAccept;
        case PhysicalKey::Escape:
        case PhysicalKey::GamepadFaceButtonRight:
            return DigitalAction::MenuBack;
        default:
            return {};
    }
}

auto menu_command(DigitalAction action) -> std::optional<MenuCommand> {
    switch (action) {
        case DigitalAction::MenuUp:
            return MenuCommand::Up;
        case DigitalAction::MenuDown:
            return MenuCommand::Down;
        case DigitalAction::MenuLeft:
            return MenuCommand::Left;
        case DigitalAction::MenuRight:
            return MenuCommand::Right;
        case DigitalAction::MenuNext:
            return MenuCommand::Next;
        case DigitalAction::MenuPrevious:
            return MenuCommand::Previous;
        case DigitalAction::MenuAccept:
            return MenuCommand::Accept;
        case DigitalAction::MenuBack:
            return MenuCommand::Back;
        default:
            return {};
    }
}
auto observer_action(PhysicalKey key) -> std::optional<DigitalAction> {
    switch (key) {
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

InputSystem::InputSystem(ControlsSettings const& controls,
                         ObserverSettings observer_settings,
                         std::pmr::memory_resource& memory)
    : controls_{controls}
    , observer_settings_{observer_settings}
    , commands_{&memory}
    , ship_events_{&memory}
    , state_{memory}
    , observer_{.speed = initial_observer_speed(observer_settings)}
    , routed_buttons_{&memory} {
    flight_.reset(state_);
}
auto InputSystem::window_input_mode() const -> WindowInputMode {
    using enum WindowInputMode;
    switch (route_.context) {
        case InputContext::Gameplay:
            return RelativeMouse;
        case InputContext::Observer:
            return observer_.look == ObserverLookMode::Camera ? RelativeMouse : Pointer;
        case InputContext::Menu:
            return menu_mode_ == MenuInputMode::TextEntry ? TextEntry : Pointer;
        case InputContext::Benchmark:
            return Pointer;
    }
    std::unreachable();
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
    auto const first{state_.transitions.size()};
    for (auto const& button : routed_buttons_) {
        state_.button(button.action, ButtonState::Released);
    }
    publish_transitions(first);
    routed_buttons_.clear();
    repeat_delays_ = {};
    observer_.look = ObserverLookMode::Pointer;
    state_.axes_2d[Axis2dAction::ObserverLookDelta] = {};
}
void InputSystem::synchronize(PhysicalInputSystem& devices, InputRoute route, MenuInputMode mode) {
    if (mode != menu_mode_) {
        menu_mode_ = mode;
        repeat_delays_ = {};
        if (route_.context == InputContext::Menu) {
            release_context();
        }
    }
    if (route != route_) {
        release_context();
        route_ = route;
        refresh_bindings(devices);
    }
    devices.set_window_modes(window_input_mode());
}
void InputSystem::refresh_bindings(PhysicalInputSystem& devices) {
    auto const first{state_.transitions.size()};
    flight_.reset(state_);
    publish_transitions(first);

    auto& physical{devices.state()};
    if (route_.context == InputContext::Gameplay && physical.focus == WindowFocus::Gained) {
        for (auto key : physical.held) {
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
void InputSystem::publish_transitions(std::size_t first) {
    for (auto const payload : std::span{state_.transitions}.subspan(first)) {
        if (auto command{menu_command(payload.action)}) {
            if (payload.state == ButtonState::Pressed) {
                commands_.push_back(InputCommand::make_navigation(*command));
            }
            continue;
        }
        if (payload.state == ButtonState::Pressed) {
            using enum host::PlayerAction;
            switch (payload.action) {
                case DigitalAction::Pause:
                    commands_.push_back(InputCommand::make_action(
                        route_.resume_available ? RequestResume : OpenPause));
                    break;
                case DigitalAction::BenchmarkNext:
                    commands_.push_back(InputCommand::make_action(BenchmarkNext));
                    break;
                case DigitalAction::BenchmarkActivate:
                    commands_.push_back(InputCommand::make_action(BenchmarkActivate));
                    break;
                case DigitalAction::BenchmarkToggle:
                    commands_.push_back(InputCommand::make_action(ToggleBenchmark));
                    break;
                case DigitalAction::BenchmarkEnd:
                    commands_.push_back(InputCommand::make_action(EndBenchmark));
                    break;
                default:
                    break;
            }
        }
    }
}
void InputSystem::routed_button(PhysicalKey key, DigitalAction action, ButtonState edge) {
    auto found{std::ranges::find(routed_buttons_, key, &RoutedButton::key)};
    if (edge == ButtonState::Pressed) {
        if (found != routed_buttons_.end()) {
            return;
        }
        routed_buttons_.push_back({key, action});
    } else {
        if (found == routed_buttons_.end()) {
            return;
        }
        action = found->action;
        routed_buttons_.erase(found);
    }

    auto const direction{std::ranges::find(digital_action_repeatable_navigation_values, action)};
    if (direction != digital_action_repeatable_navigation_values.end() && is_gamepad_control(key)) {
        auto& delay{
            repeat_delays_[direction - digital_action_repeatable_navigation_values.begin()]};
        if (edge == ButtonState::Pressed && delay == 0.) {
            delay = 0.4;
        } else if (edge == ButtonState::Released &&
                   !std::ranges::any_of(routed_buttons_, [action](auto source) {
                       return source.action == action && is_gamepad_control(source.key);
                   })) {
            delay = 0.;
        }
    }
    if (edge == ButtonState::Released &&
        std::ranges::contains(routed_buttons_, action, &RoutedButton::action)) {
        return;
    }
    auto const first{state_.transitions.size()};
    state_.button(action, edge);
    publish_transitions(first);
    if (action == DigitalAction::ObserverToggleLook && first != state_.transitions.size() &&
        edge == ButtonState::Pressed) {
        observer_.look = observer_.look == ObserverLookMode::Pointer ? ObserverLookMode::Camera
                                                                     : ObserverLookMode::Pointer;
    }
}
void InputSystem::button(PhysicalInputSystem& devices,
                         PhysicalKey key,
                         ButtonState edge,
                         bool repeat) {
    auto const down{edge != ButtonState::Released};
    if (route_.context == InputContext::Menu && menu_mode_ == MenuInputMode::BindingCapture) {
        if (down && !repeat) {
            commands_.push_back(InputCommand::make_capture(key));
        }
        return;
    }
    if ((route_.resume_available || route_.context == InputContext::Observer ||
         route_.context == InputContext::Gameplay) &&
        (route_.context == InputContext::Gameplay || is_pause_button(controls_.bindings, key))) {
        auto const first{state_.transitions.size()};
        if (!repeat) {
            flight_.button(state_, key, edge, controls_, route_.context);
        }
        publish_transitions(first);
        return;
    }
    if (window_input_mode() == WindowInputMode::TextEntry && key != PhysicalKey::Tab &&
        key != PhysicalKey::Escape && key != PhysicalKey::Enter &&
        key != PhysicalKey::NumPadEnter && !is_gamepad_control(key)) {
        return;
    }
    if (repeat || edge == ButtonState::Released) {
        auto const source{std::ranges::find(routed_buttons_, key, &RoutedButton::key)};
        if (source != routed_buttons_.end() && (!repeat || route_.context == InputContext::Menu)) {
            if (repeat) {
                if (auto command{menu_command(source->action)};
                    command && !is_single_press(*command)) {
                    commands_.push_back(InputCommand::make_navigation(*command));
                }
            } else {
                routed_button(key, source->action, edge);
            }
        }
        return;
    }

    auto& physical{devices.state()};
    auto const navigation{
        menu_action(key,
                    route_.context == InputContext::Menu &&
                        (physical.modifiers.left_shift() || physical.modifiers.right_shift()))};
    if (route_.context == InputContext::Menu && navigation) {
        routed_button(key, *navigation, edge);
        return;
    }
    if (route_.context == InputContext::Observer) {
        if (auto action{observer_action(key)}) {
            routed_button(key, *action, edge);
        }
        return;
    }
    if (route_.context == InputContext::Benchmark) {
        if (navigation) {
            auto const action{
                *navigation == DigitalAction::MenuAccept ? DigitalAction::BenchmarkActivate
                : *navigation == DigitalAction::MenuBack ? DigitalAction::BenchmarkEnd
                                                         : DigitalAction::BenchmarkNext};
            routed_button(key, action, edge);
        } else if (is_pause_button(controls_.bindings, key)) {
            routed_button(key, DigitalAction::BenchmarkToggle, edge);
        }
    }
}
void InputSystem::map_events(PhysicalInputSystem& devices, PhysicalInputBatch const& events) {
    auto const previous_cursor_input{cursor_input_};
    auto const button_keys{events.buttons.keys()};
    auto const button_modifiers{events.buttons.modifiers()};
    auto const button_states{events.buttons.states()};
    auto const button_repeats{events.buttons.repeats()};
    auto const pointer_keys{events.pointer_buttons.keys()};
    auto const pointer_states{events.pointer_buttons.states()};
    auto const axis_keys{events.axes.keys()};
    auto const axis_positions{events.axes.positions()};
    auto const motion_deltas{events.motions.deltas()};
    auto const wheel_steps{events.wheels.steps()};

    for (auto const [kind, row] : events.order) {
        switch (kind) {
            case PhysicalEventKind::Button:
                apply_button(devices,
                             button_keys[row],
                             button_modifiers[row],
                             button_states[row],
                             button_repeats[row]);
                break;
            case PhysicalEventKind::PointerButton:
                apply_pointer_button(devices, pointer_keys[row], pointer_states[row]);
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
            case PhysicalEventKind::Text:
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
                               ButtonState state,
                               bool repeat) {
    auto& physical{devices.state()};
    if (!is_gamepad_control(key)) {
        physical.modifiers = modifiers;
    }
    if (state == ButtonState::Pressed && !repeat && physical.focus == WindowFocus::Gained &&
        (key == PhysicalKey::Enter || key == PhysicalKey::NumPadEnter) &&
        (modifiers.left_alt() || modifiers.right_alt()) &&
        !(route_.context == InputContext::Menu && menu_mode_ == MenuInputMode::BindingCapture)) {
        commands_.push_back(InputCommand::make_toggle_fullscreen());
        return;
    }
    if (!physical.track_button(key, state, repeat) || physical.focus == WindowFocus::Lost) {
        return;
    }
    if (is_gamepad_control(key) && state == ButtonState::Pressed) {
        cursor_input_ = CursorInput::Gamepad;
    }

    button(devices, key, state, repeat);
}
void InputSystem::apply_pointer_button(PhysicalInputSystem& devices,
                                       PhysicalKey key,
                                       ButtonState state) {
    auto& physical{devices.state()};
    if (!physical.track_button(key, state) || physical.focus == WindowFocus::Lost) {
        return;
    }
    cursor_input_ = CursorInput::Pointer;

    if (route_.context == InputContext::Menu &&
        (menu_mode_ == MenuInputMode::BindingCapture ||
         (route_.resume_available && is_pause_button(controls_.bindings, key)))) {
        button(devices, key, state);
        return;
    }
    if (route_.context != InputContext::Menu &&
        !(route_.context == InputContext::Benchmark && key == PhysicalKey::LeftMouseButton)) {
        button(devices, key, state);
    }
}
void InputSystem::apply_motion(PhysicalInputSystem& devices, Vector2f delta) {
    auto& physical{devices.state()};
    if (physical.focus == WindowFocus::Lost) {
        return;
    }
    if (delta.x() != 0.f || delta.y() != 0.f) {
        cursor_input_ = CursorInput::Pointer;
    }

    if (route_.context == InputContext::Gameplay) {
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

    if (route_.context == InputContext::Menu) {
        if (menu_mode_ == MenuInputMode::BindingCapture) {
            if (steps != 0.f) {
                commands_.push_back(InputCommand::make_capture(
                    steps > 0.f ? PhysicalKey::MouseScrollUp : PhysicalKey::MouseScrollDown));
            }
            return;
        }
    } else if (route_.context == InputContext::Observer) {
        auto const step{observer_settings_.speed_step.get()};
        observer_.speed =
            std::clamp(observer_.speed + steps * step, step, observer_settings_.max_speed.get());
    } else if (route_.context == InputContext::Gameplay && steps != 0.f) {
        auto const key{steps > 0.f ? PhysicalKey::MouseScrollUp : PhysicalKey::MouseScrollDown};
        button(devices, key, ButtonState::Pressed);
        button(devices, key, ButtonState::Released);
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

    if (focused && route_.context == InputContext::Menu &&
        menu_mode_ == MenuInputMode::BindingCapture) {
        if (edge == ButtonState::Pressed) {
            commands_.push_back(InputCommand::make_capture(key));
        }
    } else if (focused && route_.context == InputContext::Gameplay) {
        if (edge) {
            flight_.button(state_, key, *edge, controls_, route_.context);
        }
        flight_.axis(state_, key, sample, controls_);
    }
    auto direction = [&](PhysicalKey key, float position) {
        if (key != PhysicalKey::Unbound) {
            if (auto change{physical.axis_edge(key, position)};
                change && focused &&
                !(route_.context == InputContext::Menu &&
                  menu_mode_ == MenuInputMode::BindingCapture)) {
                button(devices, key, *change);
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
    for (auto key : physical.held) {
        if (physical.focus == WindowFocus::Gained && is_gamepad_control(key)) {
            button(devices, key, ButtonState::Released);
        }
    }
    std::erase_if(physical.held, [](PhysicalKey key) { return is_gamepad_control(key); });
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
    flight_.reset(state_);
    physical.modifiers = {};
}
void InputSystem::repeat_navigation(PhysicalInputSystem const& devices, double seconds) {
    if (!devices.focused()) {
        return;
    }
    for (std::size_t i{}; i < digital_action_repeatable_navigation_values.size(); ++i) {
        auto& delay{repeat_delays_[i]};
        if (delay > 0.) {
            delay -= seconds;
            if (delay <= 0.) {
                auto const command{menu_command(digital_action_repeatable_navigation_values[i])};
                assert(command);
                commands_.push_back(InputCommand::make_navigation(*command));
                delay = 0.1;
            }
        }
    }
}
auto InputSystem::observer_input() const -> ObserverInput {
    assert(route_.context == InputContext::Observer);
    auto const& held{state_.held};
    auto const look{state_.axes_2d[Axis2dAction::ObserverLookDelta]};
    auto const speed{std::min(observer_.speed * (held.observer_fast() ? 4.f : 1.f),
                              observer_settings_.max_speed.get())};
    return {float(held.observer_right() - held.observer_left()),
            float(held.observer_forward() - held.observer_backward()),
            float(held.observer_up() - held.observer_down()),
            look.x() * 0.1f,
            look.y() * 0.1f,
            speed};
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
