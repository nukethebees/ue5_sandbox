#include "app/window.h"

#include "app/native_endpoint.h"
#include <ioj/files.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cstdio>
#include <expected>
#include <format>
#include <memory>
#include <print>
#include <sstream>
#include <system_error>
#include <utility>

namespace ioj {
static_assert(WindowPosition::automatic == SDL_WINDOWPOS_UNDEFINED);

Window::~Window() {
    if (window_) {
        SDL_DestroyWindow(window_);
    }
}

Window::Window(Window&& other) noexcept
    : activations_{std::move(other.activations_)}
    , window_{std::exchange(other.window_, nullptr)}
    , position_file_{std::move(other.position_file_)}
    , floating_position_{other.floating_position_}
    , supported_resolutions_{std::move(other.supported_resolutions_)} {}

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

auto Window::restore_position(WindowPosition requested) -> PlatformResult {
    if (requested == WindowPosition{}) {
        auto contents{read_file(position_file_)};
        if (!contents) {
            if (contents.error().system_error != std::errc::no_such_file_or_directory) {
                std::println(stderr,
                             "Cannot read {}: {}",
                             path_to_utf8(position_file_),
                             contents.error().system_error.message());
            }
            return {};
        }

        std::istringstream input{std::move(*contents)};
        if (!(input >> requested.x >> requested.y) || !(input >> std::ws).eof()) {
            std::println(stderr, "Invalid window coordinates in {}", path_to_utf8(position_file_));
            return {};
        }
    }

    if (!SDL_SetWindowPosition(window_, requested.x, requested.y) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    return {};
}

auto Window::save_position() -> PlatformResult {
    auto const flags{SDL_GetWindowFlags(window_)};
    if (flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_FULLSCREEN)) {
        return {};
    }

    if (!(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED)) &&
        !SDL_GetWindowPosition(window_, &floating_position_.x, &floating_position_.y)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    if (floating_position_ == WindowPosition{}) {
        return {};
    }
    return write_text_file_atomically(
        position_file_, std::format("{} {}\n", floating_position_.x, floating_position_.y));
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
    settings.set_running_display(*actual);
    return synchronize(endpoint, host::ViewportOperation::Resize);
}

auto Window::toggle_fullscreen() -> PlatformResult {
    auto const fullscreen{(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0};
    if (!SDL_SetWindowFullscreen(window_, !fullscreen) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    return {};
}

void Window::queue_activations(host::NativeEndpoint& endpoint) {
    for (auto const& event : activations_) {
        endpoint.activate_window(event);
    }
    activations_.clear();
}

auto Window::configure(WindowDisplaySettings requested)
    -> std::expected<WindowDisplaySettings, std::string> {
    bool const fullscreen{requested.mode != GameWindowMode::Windowed};
    if (!SDL_SetWindowFullscreen(window_, fullscreen) ||
        (!fullscreen &&
         !SDL_SetWindowSize(window_, requested.resolution.width, requested.resolution.height)) ||
        !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    auto actual{display()};
    if (actual && !fullscreen && actual->resolution != requested.resolution) {
        return std::unexpected{"SDL did not apply the requested client size"};
    }
    return actual;
}

auto Window::synchronize(host::NativeEndpoint& endpoint, host::ViewportOperation operation)
    -> PlatformResult {
    int x{};
    int y{};
    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    if (!SDL_GetWindowPosition(window_, &x, &y)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    if (!(SDL_GetWindowFlags(window_) &
          (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED))) {
        floating_position_ = {x, y};
    }

    queue_activations(endpoint);
    endpoint.update_viewport({operation, x, y, actual->resolution});
    return {};
}

auto Window::display() const -> std::expected<WindowDisplaySettings, std::string> {
    WindowDisplaySettings actual;
    if (!SDL_GetWindowSizeInPixels(window_, &actual.resolution.width, &actual.resolution.height)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    actual.mode = SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN ? GameWindowMode::Borderless
                                                                      : GameWindowMode::Windowed;
    return actual;
}
}
