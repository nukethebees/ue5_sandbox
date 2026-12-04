#pragma once

#include "player/engine.h"
#include <ioj/host/messages.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_video.h>

#include <chrono>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ioj {
class PlayerSettings;
namespace host {
struct NativeEndpoint;
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
class Window {
  public:
    ~Window();
    Window(Window const&) = delete;
    auto operator=(Window const&) -> Window& = delete;

    Window(Window&& other) noexcept;
    auto operator=(Window&& other) noexcept -> Window&;
    static auto create() -> std::expected<Window, std::string>;
    auto desktop_resolution() const -> std::expected<ScreenResolution, std::string>;
    auto sdl_window() const -> SDL_Window* { return window_; }
    auto supported_resolutions() const -> std::vector<ScreenResolution> const& {
        return supported_resolutions_;
    }
    auto refresh_resolutions() -> PlatformResult;
    void set_placement(std::filesystem::path const& local_config_directory,
                       std::optional<SDL_Point> position,
                       bool remember);
    void update_placement(bool viewport_changed);
    void finish_placement();
    auto show(PlayerSettings& settings, host::NativeEndpoint& endpoint) -> PlatformResult;
    auto synchronize_resize(PlayerSettings& settings, host::NativeEndpoint& endpoint)
        -> PlatformResult;
    auto preview(WindowDisplaySettings requested, host::NativeEndpoint& endpoint) -> PlatformResult;
    auto revert_preview(host::NativeEndpoint& endpoint, host::ViewportOperation operation)
        -> PlatformResult;
    auto has_preview() const -> bool { return preview_.has_value(); }
    void finish_revert() { preview_.reset(); }
    auto activations() -> std::vector<host::WindowActivation>& { return activations_; }
    void queue_activations(host::NativeEndpoint& endpoint);
    auto verify_preview() const -> PlatformResult;
    void keep_preview(PlayerSettings& settings);
    auto configure(WindowDisplaySettings requested)
        -> std::expected<WindowDisplaySettings, std::string>;

  private:
    explicit Window(SDL_Window* window)
        : window_{window} {}
    auto synchronize(host::NativeEndpoint& endpoint, host::ViewportOperation operation)
        -> PlatformResult;

    auto display() const -> std::expected<WindowDisplaySettings, std::string>;
    auto place_window() -> PlatformResult;
    void capture_placement();
    void write_placement();
    struct Preview {
        SDL_Rect floating;
        SDL_WindowFlags flags;
        WindowDisplaySettings requested;
    };
    struct Placement {
        std::filesystem::path file;
        std::optional<SDL_Point> requested;
        std::optional<SDL_Point> last_normal;
        std::optional<std::chrono::steady_clock::time_point> save_deadline;
    };
    std::vector<host::WindowActivation> activations_;
    std::optional<Preview> preview_;
    Placement placement_;
    SDL_Window* window_{};
    std::vector<ScreenResolution> supported_resolutions_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
