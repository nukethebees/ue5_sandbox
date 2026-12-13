#include "player/window.h"

#include "player/native_endpoint.h"
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <memory>
#include <utility>

namespace ioj {
Window::~Window() {
    if (window_) {
        SDL_DestroyWindow(window_);
    }
}

Window::Window(Window&& other) noexcept
    : activations_{std::move(other.activations_)}
    , preview_{std::exchange(other.preview_, {})}
    , window_{std::exchange(other.window_, nullptr)}
    , position_file_{std::move(other.position_file_)}
    , floating_position_{other.floating_position_}
    , supported_resolutions_{std::move(other.supported_resolutions_)} {}

auto Window::operator=(Window&& other) noexcept -> Window& {
    if (this != &other) {
        Window previous{std::move(*this)};
        window_ = std::exchange(other.window_, nullptr);
        activations_ = std::move(other.activations_);
        preview_ = std::exchange(other.preview_, {});
        position_file_ = std::move(other.position_file_);
        floating_position_ = other.floating_position_;
        supported_resolutions_ = std::move(other.supported_resolutions_);
    }
    return *this;
}

auto Window::create(std::filesystem::path position_file) -> std::expected<Window, std::string> {
    Window result{
        SDL_CreateWindow("Isle of Jebbers",
                         startup_size.width,
                         startup_size.height,
                         SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY)};
    if (!result.window_) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    result.position_file_ = std::move(position_file);
    return result;
}

auto Window::desktop_resolution() const -> std::expected<ScreenResolution, std::string> {
    auto const* mode{SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_))};
    if (!mode) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    return ScreenResolution{mode->w, mode->h};
}

auto Window::refresh_resolutions() -> PlatformResult {
    int count{};
    auto** modes{SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(window_), &count)};
    if (!modes) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    std::unique_ptr<SDL_DisplayMode* [], decltype(&SDL_free)> const display_modes {
        modes, SDL_free
    };
    supported_resolutions_.clear();
    for (int index{}; index < count; ++index) {
        ScreenResolution const resolution{display_modes[index]->w, display_modes[index]->h};
        if (std::ranges::find(supported_resolutions_, resolution) == supported_resolutions_.end()) {
            supported_resolutions_.push_back(resolution);
        }
    }
    return {};
}

void Window::queue_activations(host::NativeEndpoint& endpoint) {
    for (auto const& event : activations_) {
        endpoint.activate_window(event);
    }
    activations_.clear();
}

auto Window::show(PlayerSettings& settings, host::NativeEndpoint& endpoint) -> PlatformResult {
    if (!SDL_ShowWindow(window_) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    settings.set_running_display(*actual);
    return synchronize(endpoint, host::ViewportOperation::Show);
}

auto Window::synchronize_resize(PlayerSettings& settings, host::NativeEndpoint& endpoint)
    -> PlatformResult {
    if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) {
        return {};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    if (!preview_) {
        settings.set_running_display(*actual);
    }
    return synchronize(endpoint, host::ViewportOperation::Resize);
}
}
