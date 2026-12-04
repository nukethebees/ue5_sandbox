#pragma once

#include "player/input/physical/physical_input.h"
#include "player/input/physical/physical_input_batch.h"
#include <ioj/input/physical/keyboard_layout.h>
#include <ioj/input/physical/window_input_events.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>

struct SDL_Window;

namespace ioj {
class PhysicalInputSystem {
  public:
    struct EventRoute;
    explicit PhysicalInputSystem(SDL_Window& window);
    ~PhysicalInputSystem();
    PhysicalInputSystem(PhysicalInputSystem const&) = delete;
    auto operator=(PhysicalInputSystem const&) -> PhysicalInputSystem& = delete;

    void set_window_modes(bool relative_mouse, bool text_input);
    auto poll(EventRoute const* route = nullptr) -> WindowInputEvents;
    auto events() const -> PhysicalInputBatch const& { return events_; }
    auto state() -> PhysicalInputState& { return state_; }
    auto keyboard() const -> KeyboardLayout const& { return layout_; }
    auto focused() const -> bool;
    // SDL_Event is the SDL input ABI.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#endif
    struct EventRoute {
        SDL_EventFilter filter;
        void* context;
        void (*open_diagnostics)(void*);
    };
  private:
    void collect(SDL_Event const& event);
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    SDL_Window& window_;
    KeyboardLayout layout_;
    PhysicalInputBatch events_;
    PhysicalInputState state_;
    SDL_Gamepad* gamepad_{};
};
}
