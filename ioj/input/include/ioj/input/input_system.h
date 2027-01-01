#pragma once

#include <ioj/input/input_actions.h>
#include <ioj/input/logical/flight_input.h>
#include <ioj/input/observer_input.h>
#include <ioj/input/physical/physical_input_batch.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/input/physical/window_input_events.h>
#include <ioj/settings/application_settings.h>
#include <ioj/sim/player/player_input_frame.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <span>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif

namespace ioj {
struct ObserverInputState {
    float speed{};
    ObserverLookMode look{ObserverLookMode::Pointer};

    bool movement_locked{};
};

auto level_abort_requested(PhysicalInputSystem const& devices) -> bool;

class InputSystem {
  public:
    InputSystem(ControlsSettings const& controls, ObserverSettings observer_settings);
    auto poll(PhysicalInputSystem& devices) -> WindowInputEvents;
    void map_pending_events(PhysicalInputSystem& devices);
    auto commands() const -> std::span<host::PlayerAction const> { return commands_; }
    auto ship_input() -> sim::player::PlayerInputFrame;
    void synchronize(PhysicalInputSystem& devices, InputContext context);
    void refresh_bindings(PhysicalInputSystem& devices);

    void map_events(PhysicalInputSystem& devices, PhysicalInputBatch const& events);
    auto window_input_mode() const -> WindowInputMode;
    auto observer_input() const -> ObserverInput;
    void set_camera_lock(bool locked);
    void toggle_camera_lock();
  private:
    enum class CursorInput : std::uint8_t { Pointer, Gamepad };

    void button(PhysicalKey key, ButtonState edge);
    void apply_button(PhysicalInputSystem& devices,
                      PhysicalKey key,
                      host::Modifiers modifiers,
                      ButtonState state);
    void apply_axis(PhysicalInputSystem& devices, PhysicalKey key, float position);
    void apply_motion(PhysicalInputSystem& devices, Vector2f delta);
    void apply_wheel(PhysicalInputSystem& devices, float steps);
    void apply_focus(PhysicalInputSystem& devices, WindowFocus focus);
    void apply_disconnect(PhysicalInputSystem& devices);
    void release_context();

    ControlsSettings const& controls_;
    ObserverSettings observer_settings_;
    VirtualArray<host::PlayerAction> commands_;
    VirtualArray<sim::player::PlayerInputKind> ship_events_;
    LogicalInputState state_;
    FlightInputState flight_;
    ObserverInputState observer_;
    InputContext context_{};
    CursorInput cursor_input_{CursorInput::Pointer};
};
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
