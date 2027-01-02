#pragma once

#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>
#include <ioj/settings/window_position.h>

#include <SDL3/SDL_video.h>

namespace ioj {
class PlayerSettings;

class Window {
  public:
    Window() noexcept = default;
    explicit Window(SDL_Window* window) noexcept
        : window_{window} {}

    ~Window();

    Window(Window const&) = delete;
    Window(Window&& other) noexcept;

    auto operator=(Window const&) -> Window& = delete;
    auto operator=(Window&& other) noexcept -> Window&;

    static auto create() noexcept -> Window;
    auto desktop_resolution() const noexcept -> ScreenResolution;
    auto sdl_window() const noexcept -> SDL_Window* { return window_; }
    void set_position(WindowPosition requested) noexcept;
    void show(PlayerSettings& settings) noexcept;
    void synchronize_resize(PlayerSettings& settings) noexcept;
    void toggle_fullscreen() noexcept;
    auto configure(WindowDisplaySettings requested) noexcept -> WindowDisplaySettings;
    auto is_hidden_or_minimized() const noexcept -> bool;

  private:
    auto display() const noexcept -> WindowDisplaySettings;

    SDL_Window* window_{};
};
}
