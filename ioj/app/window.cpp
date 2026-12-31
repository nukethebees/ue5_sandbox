#include "app/window.h"

#include "app/application_errors.h"
#include <ioj/profiling/scope.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ioj {
static_assert(WindowPosition::automatic == SDL_WINDOWPOS_UNDEFINED);

Window::~Window() {
    if (window_) {
        SDL_DestroyWindow(window_);
    }
}

Window::Window(Window&& other) noexcept
    : window_{std::exchange(other.window_, nullptr)} {}

auto Window::create(ApplicationErrors& errors) noexcept -> std::expected<Window, ErrorHandle> {
    IOJ_PROFILE_SCOPE("Window::create");
    Window result{SDL_CreateWindow("Isle of Jebbers",
                                   startup_size.width,
                                   startup_size.height,
                                   SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN)};
    if (!result.window_) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }

    return result;
}

auto Window::desktop_resolution(ApplicationErrors& errors) const noexcept
    -> std::expected<ScreenResolution, ErrorHandle> {
    auto const* mode{SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_))};
    if (!mode) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }

    return ScreenResolution{mode->w, mode->h};
}

auto Window::set_position(WindowPosition requested, ApplicationErrors& errors) noexcept
    -> std::optional<ErrorHandle> {
    if (!SDL_SetWindowPosition(window_, requested.x, requested.y) || !SDL_SyncWindow(window_)) {
        return errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError());
    }
    return {};
}

auto Window::show(PlayerSettings& settings) -> PlatformResult {
    if (!SDL_ShowWindow(window_) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::string{actual.error()}};
    }
    settings.set_running_display(*actual);
    return {};
}

auto Window::synchronize_resize(PlayerSettings& settings) -> PlatformResult {
    if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) {
        return {};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::string{actual.error()}};
    }
    settings.set_running_display(*actual);
    return {};
}

auto Window::toggle_fullscreen() -> PlatformResult {
    auto const fullscreen{(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0};
    if (!SDL_SetWindowFullscreen(window_, !fullscreen) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    return {};
}

auto Window::configure(WindowDisplaySettings requested, ApplicationErrors& errors) noexcept
    -> std::expected<WindowDisplaySettings, ErrorHandle> {
    IOJ_PROFILE_SCOPE("Window::configure");
    bool const fullscreen{requested.mode != GameWindowMode::Windowed};
    if (!SDL_SetWindowFullscreen(window_, fullscreen) ||
        (!fullscreen &&
         !SDL_SetWindowSize(window_, requested.resolution.width, requested.resolution.height)) ||
        !SDL_SyncWindow(window_)) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }
    auto actual{display()};
    if (!actual) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, actual.error())};
    }
    if (!fullscreen && actual->resolution != requested.resolution) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError,
                                            "SDL did not apply the requested client size")};
    }
    return *actual;
}

auto Window::display() const noexcept -> std::expected<WindowDisplaySettings, std::string_view> {
    WindowDisplaySettings actual;
    if (!SDL_GetWindowSizeInPixels(window_, &actual.resolution.width, &actual.resolution.height)) {
        return std::unexpected{SDL_GetError()};
    }
    actual.mode = SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN ? GameWindowMode::Borderless
                                                                      : GameWindowMode::Windowed;
    return actual;
}
}
