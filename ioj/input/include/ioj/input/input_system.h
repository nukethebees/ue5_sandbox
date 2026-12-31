#pragma once

#include <ioj/enum_traits.h>
#include <ioj/input/input_command.h>
#include <ioj/input/logical/flight_input.h>
#include <ioj/input/observer_input.h>
#include <ioj/input/physical/physical_input_batch.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/input/physical/window_input_events.h>
#include <ioj/settings/application_settings.h>
#include <ioj/sim/player/player_input_frame.h>
#include <ioj/virtual_array.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct InputRoute {
    InputContext context{};
    bool resume_available{};
    bool operator==(InputRoute const&) const = default;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct ObserverInputState {
    float speed{};
    ObserverLookMode look{ObserverLookMode::Pointer};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool movement_locked{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
};

auto level_abort_requested(PhysicalInputSystem const& devices) -> bool;

class InputSystem {
  public:
    InputSystem(ControlsSettings const& controls, ObserverSettings observer_settings);
    auto poll(PhysicalInputSystem& devices) -> WindowInputEvents;
    void map_pending_events(PhysicalInputSystem& devices);
    auto commands() const -> std::span<InputCommand const> { return commands_; }
    auto ship_input() -> sim::player::PlayerInputFrame;
    void synchronize(PhysicalInputSystem& devices, InputRoute route, MenuInputMode mode);
    void refresh_bindings(PhysicalInputSystem& devices);

    void map_events(PhysicalInputSystem& devices, PhysicalInputBatch const& events);
    void repeat_navigation(PhysicalInputSystem const& devices, double seconds);
    auto window_input_mode() const -> WindowInputMode;
    auto observer_input() const -> ObserverInput;
    void set_camera_lock(bool locked);
    void toggle_camera_lock();
  private:
    enum class CursorInput : std::uint8_t { Pointer, Gamepad };

    struct RoutedButton {
        PhysicalKey key;
        DigitalAction action;
    };

    void button(PhysicalInputSystem& devices,
                PhysicalKey key,
                ButtonState edge,
                bool repeat = false);
    void routed_button(PhysicalKey key, DigitalAction action, ButtonState edge);
    auto routed_buttons() -> std::span<RoutedButton> {
        return std::span{routed_buttons_}.first(routed_count_);
    }
    void publish_transitions(std::size_t first);
    void apply_button(PhysicalInputSystem& devices,
                      PhysicalKey key,
                      host::Modifiers modifiers,
                      ButtonState state,
                      bool repeat);
    void apply_pointer_button(PhysicalInputSystem& devices, PhysicalKey key, ButtonState state);
    void apply_axis(PhysicalInputSystem& devices, PhysicalKey key, float position);
    void apply_motion(PhysicalInputSystem& devices, Vector2f delta);
    void apply_wheel(PhysicalInputSystem& devices, float steps);
    void apply_focus(PhysicalInputSystem& devices, WindowFocus focus);
    void apply_disconnect(PhysicalInputSystem& devices);
    void release_context();

    ControlsSettings const& controls_;
    ObserverSettings observer_settings_;
    VirtualArray<InputCommand> commands_;
    VirtualArray<sim::player::PlayerInputKind> ship_events_;
    LogicalInputState state_;
    FlightInputState flight_;
    ObserverInputState observer_;
    std::array<RoutedButton, EnumTraits<PhysicalKey>::values.size()> routed_buttons_{};
    std::size_t routed_count_{};
    std::array<double, digital_action_repeatable_navigation_values.size()> repeat_delays_{};
    InputRoute route_{};
    CursorInput cursor_input_{CursorInput::Pointer};
    MenuInputMode menu_mode_{};
};
}
