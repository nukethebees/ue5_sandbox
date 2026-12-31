#pragma once

#include "app/application_error.h"
#include "app/engine.h"
#include <ioj/file_manager.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>
#include <ioj/settings/window_position.h>

#include <SDL3/SDL_video.h>

#include <expected>
#include <string>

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
    auto restore_position(FileManager const& files, FileId position_file, WindowPosition requested)
        -> PlatformResult;
    auto save_position(FileManager& files, FileId position_file) -> PlatformResult;
    auto show(PlayerSettings& settings) -> PlatformResult;
    auto synchronize_resize(PlayerSettings& settings) -> PlatformResult;
    auto toggle_fullscreen() -> PlatformResult;
    auto configure(WindowDisplaySettings requested)
        -> std::expected<WindowDisplaySettings, std::string>;

  private:
    explicit Window(SDL_Window* window) noexcept
        : window_{window} {}
    auto update_position() -> PlatformResult;

    auto display() const -> std::expected<WindowDisplaySettings, std::string>;

    SDL_Window* window_{};
    WindowPosition floating_position_;
};
}
