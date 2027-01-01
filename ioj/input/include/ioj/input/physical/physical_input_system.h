#pragma once

#include <ioj/input/physical/physical_input_batch.h>
#include <ioj/input/physical/physical_input_state.h>
#include <ioj/input/physical/window_input_events.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>

#include <cstdint>

struct SDL_Window;

namespace ioj {
enum class WindowInputMode : std::uint8_t { Pointer, RelativeMouse };

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#endif

class PhysicalInputSystem {
  public:
    explicit PhysicalInputSystem(SDL_Window& window);

    ~PhysicalInputSystem();

    PhysicalInputSystem(PhysicalInputSystem const&) = delete;
    PhysicalInputSystem(PhysicalInputSystem&& other) noexcept;

    auto operator=(PhysicalInputSystem const&) -> PhysicalInputSystem& = delete;
    auto operator=(PhysicalInputSystem&& other) noexcept -> PhysicalInputSystem&;

    void set_window_modes(SDL_Window& window, WindowInputMode mode);
    void set_cursor_visible(bool visible);
    auto poll(SDL_Window& window) -> WindowInputEvents;
    auto events() const -> PhysicalInputBatch const& { return events_; }
    auto state() -> PhysicalInputState& { return state_; }
    auto focused(SDL_Window& window) const -> bool;
  private:
    // SDL_Event is the SDL input ABI.

    void collect(SDL_Window& window, SDL_Event const& event);

    PhysicalInputBatch events_;
    PhysicalInputState state_;
    SDL_Gamepad* gamepad_{};
};
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
