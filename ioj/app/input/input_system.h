#pragma once

#include "app/input/physical/physical_input_batch.h"
#include "app/input/physical/physical_input_system.h"
#include <ioj/input/input_command.h>
#include <ioj/input/logical/flight_input.h>
#include <ioj/input/observer_input.h>
#include <ioj/input/physical/window_input_events.h>
#include <ioj/settings/application_settings.h>
#include <ioj/sim/player/player_input_frame.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <vector>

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
};

class InputSystem {
  public:
    InputSystem(SDL_Window& window,
                ControlsSettings const& controls,
                ObserverSettings observer_settings,
                std::pmr::memory_resource& memory = *std::pmr::get_default_resource());
    auto poll() -> WindowInputEvents;
    auto events() const -> PhysicalInputBatch const& { return devices_.events(); }
    void map_pending_events();
    auto commands() const -> std::span<InputCommand const> { return commands_; }
    auto keyboard() const -> KeyboardLayout const& { return devices_.keyboard(); }
    auto ship_input() -> sim::player::PlayerInputFrame;
    void synchronize(InputRoute route, MenuInputMode mode);
    void refresh_bindings();

    void map_events(PhysicalInputBatch const& events);
    void repeat_navigation(double seconds);
    auto window_input_mode() const -> WindowInputMode;
    auto observer_input() const -> ObserverInput;
  private:
    enum class CursorInput : std::uint8_t { Pointer, Gamepad };

    struct RoutedButton {
        PhysicalKey key;
        DigitalAction action;
    };

    void button(PhysicalKey key, ButtonState edge, bool repeat = false);
    void routed_button(PhysicalKey key, DigitalAction action, ButtonState edge);
    void publish_transitions(std::size_t first);
    void apply_button(PhysicalKey key, host::Modifiers modifiers, ButtonState state, bool repeat);
    void apply_pointer_button(PhysicalKey key, ButtonState state);
    void apply_axis(PhysicalKey key, float position);
    void apply_motion(Vector2f delta);
    void apply_wheel(float steps);
    void apply_focus(WindowFocus focus);
    void apply_disconnect();
    void release_context();

    ControlsSettings const& controls_;
    ObserverSettings observer_settings_;
    PhysicalInputSystem devices_;
    PhysicalInputState& physical_;
    std::pmr::vector<InputCommand> commands_;
    std::pmr::vector<sim::player::PlayerInputKind> ship_events_;
    LogicalInputState state_;
    FlightInputState flight_;
    ObserverInputState observer_;
    std::pmr::vector<RoutedButton> routed_buttons_;
    std::array<double, digital_action_repeatable_navigation_values.size()> repeat_delays_{};
    InputRoute route_{};
    CursorInput cursor_input_{CursorInput::Pointer};
    MenuInputMode menu_mode_{};
};
}
