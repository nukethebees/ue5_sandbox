#pragma once

#include "app/engine.h"
#include <ioj/host/messages.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>
#include <ioj/settings/window_position.h>

#include <SDL3/SDL_video.h>

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace ioj {
class PlayerSettings;
namespace host {
struct NativeEndpoint;
}

class Window {
  public:
    ~Window();
    Window(Window const&) = delete;
    auto operator=(Window const&) -> Window& = delete;

    Window(Window&& other) noexcept;
    static auto create(std::filesystem::path position_file) -> std::expected<Window, std::string>;
    auto desktop_resolution() const -> std::expected<ScreenResolution, std::string>;
    auto sdl_window() const -> SDL_Window* { return window_; }
    auto supported_resolutions() const -> std::vector<ScreenResolution> const& {
        return supported_resolutions_;
    }
    auto refresh_resolutions() -> PlatformResult;
    auto restore_position(WindowPosition requested) -> PlatformResult;
    auto save_position() -> PlatformResult;
    auto show(PlayerSettings& settings, host::NativeEndpoint& endpoint) -> PlatformResult;
    auto synchronize_resize(PlayerSettings& settings, host::NativeEndpoint& endpoint)
        -> PlatformResult;
    auto toggle_fullscreen() -> PlatformResult;
    auto activations() -> std::vector<host::WindowActivation>& { return activations_; }
    void queue_activations(host::NativeEndpoint& endpoint);
    auto configure(WindowDisplaySettings requested)
        -> std::expected<WindowDisplaySettings, std::string>;

  private:
    explicit Window(SDL_Window* window)
        : window_{window} {}
    auto synchronize(host::NativeEndpoint& endpoint, host::ViewportOperation operation)
        -> PlatformResult;

    auto display() const -> std::expected<WindowDisplaySettings, std::string>;

    std::vector<host::WindowActivation> activations_;
    SDL_Window* window_{};
    std::filesystem::path position_file_;
    WindowPosition floating_position_;
    std::vector<ScreenResolution> supported_resolutions_;
};
}
