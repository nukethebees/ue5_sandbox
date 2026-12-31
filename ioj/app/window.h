#pragma once

#include "app/application_error.h"
#include "app/engine.h"
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>
#include <ioj/settings/window_position.h>

#include <SDL3/SDL_video.h>

#include <expected>
#include <optional>
#include <string_view>

namespace ioj {
class ApplicationErrors;
class PlayerSettings;

class Window {
  public:
    ~Window();
    Window(Window const&) = delete;
    auto operator=(Window const&) -> Window& = delete;

    Window(Window&& other) noexcept;
    static auto create(ApplicationErrors& errors) noexcept -> std::expected<Window, ErrorHandle>;
    auto desktop_resolution(ApplicationErrors& errors) const noexcept
        -> std::expected<ScreenResolution, ErrorHandle>;
    auto sdl_window() const -> SDL_Window* { return window_; }
    auto set_position(WindowPosition requested, ApplicationErrors& errors) noexcept
        -> std::optional<ErrorHandle>;
    auto show(PlayerSettings& settings) -> PlatformResult;
    auto synchronize_resize(PlayerSettings& settings) -> PlatformResult;
    auto toggle_fullscreen() -> PlatformResult;
    auto configure(WindowDisplaySettings requested, ApplicationErrors& errors) noexcept
        -> std::expected<WindowDisplaySettings, ErrorHandle>;

  private:
    explicit Window(SDL_Window* window) noexcept
        : window_{window} {}

    auto display() const noexcept -> std::expected<WindowDisplaySettings, std::string_view>;

    SDL_Window* window_{};
};
}
