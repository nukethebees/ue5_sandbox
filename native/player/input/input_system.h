#pragma once

#include "player/input/physical/physical_input_system.h"
#include "player/native_endpoint.h"
#include <ioj/input/input_command.h>
#include <ioj/input/logical/flight_input.h>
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
                host::NativeEndpoint& endpoint,
                std::pmr::memory_resource& memory = *std::pmr::get_default_resource());
    auto poll(PhysicalInputSystem::EventRoute const* route = nullptr) -> WindowInputEvents;
    auto has_pending_events() const -> bool { return next_event_ < devices_.events().order.size(); }
    void map_pending_events();
    auto commands() const -> std::span<InputCommand const> { return commands_; }
    auto keyboard() const -> KeyboardLayout const& { return devices_.keyboard(); }
    auto ship_input() -> sim::player::PlayerInputFrame;
    auto steering() const -> std::optional<Vector2d> {
        return state_.held.hold_to_steer() ? std::optional{state_.pointer_steering} : std::nullopt;
    }

    void synchronize(InputRoute route, MenuInputMode mode);
    void refresh_bindings();

    auto map_events(PhysicalInputBatch const& events, std::size_t first) -> std::size_t;
    void repeat_navigation(double seconds);
    auto window_input_mode() const -> WindowInputMode;
    void publish_viewer_step(double seconds);
  private:
    struct RoutedButton {
        PhysicalKey key;
        DigitalAction action;
    };

    void button(PhysicalKey key, ButtonState edge, bool repeat = false);
    void routed_button(PhysicalKey key, DigitalAction action, ButtonState edge);
    void publish_transitions(std::size_t first);
    void apply_button(PhysicalKey key, host::Modifiers modifiers, ButtonState state, bool repeat);
    void apply_pointer_button(Vector2f position,
                              PhysicalKey key,
                              ButtonState state,
                              std::uint8_t clicks);
    void apply_axis(PhysicalKey key, float position);
    void apply_motion(Vector2f position, Vector2f delta);
    void apply_wheel(Vector2f position, float steps);
    void apply_text(std::string const& text);
    void apply_focus(WindowFocus focus);
    void apply_disconnect();
    void release_context();

    ControlsSettings const& controls_;
    ObserverSettings observer_settings_;
    PhysicalInputSystem devices_;
    PhysicalInputState& physical_;
    host::NativeEndpoint& endpoint_;
    std::pmr::vector<InputCommand> commands_;
    std::pmr::vector<sim::player::PlayerInputKind> ship_events_;
    LogicalInputState state_;
    FlightInputState flight_;
    ObserverInputState observer_;
    std::pmr::vector<RoutedButton> routed_buttons_;
    std::array<double, digital_action_repeatable_navigation_values.size()> repeat_delays_{};
    std::size_t next_event_{};
    std::uint8_t pointer_capture_{};
    InputRoute route_{};
    CursorInput cursor_input_{CursorInput::Pointer};
    MenuInputMode menu_mode_{};
};
}
