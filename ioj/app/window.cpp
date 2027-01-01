#include "app/window.h"

#include "app/engine.h"
#include <ioj/profiling/scope.h>
#include <ioj/require.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <source_location>
#include <utility>

namespace ioj {
static_assert(WindowPosition::automatic == SDL_WINDOWPOS_UNDEFINED);

namespace {
void require_sdl(bool success,
                 std::source_location location = std::source_location::current()) noexcept {
    if (!success) {
        require(false, SDL_GetError(), location);
    }
}
}

Window::~Window() {
    if (window_) {
        SDL_DestroyWindow(window_);
    }
}

Window::Window(Window&& other) noexcept
    : window_{std::exchange(other.window_, nullptr)} {}

auto Window::operator=(Window&& other) noexcept -> Window& {
    if (this != &other) {
        if (window_) {
            SDL_DestroyWindow(window_);
        }
        window_ = std::exchange(other.window_, nullptr);
    }
    return *this;
}

auto Window::create() noexcept -> Window {
    IOJ_PROFILE_SCOPE("Window::create");
    Window result{SDL_CreateWindow("Isle of Jebbers",
                                   startup_size.width,
                                   startup_size.height,
                                   SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN)};
    require_sdl(result.window_ != nullptr);
    return result;
}

auto Window::desktop_resolution() const noexcept -> ScreenResolution {
    auto const id{SDL_GetDisplayForWindow(window_)};
    require_sdl(id != 0);
    auto const* mode{SDL_GetDesktopDisplayMode(id)};
    require_sdl(mode != nullptr);

    return ScreenResolution{mode->w, mode->h};
}

void Window::set_position(WindowPosition requested) noexcept {
    require_sdl(SDL_SetWindowPosition(window_, requested.x, requested.y));
    require_sdl(SDL_SyncWindow(window_));
}

void Window::show(PlayerSettings& settings) noexcept {
    require_sdl(SDL_ShowWindow(window_));
    require_sdl(SDL_SyncWindow(window_));
    settings.set_running_display(display());
}

void Window::synchronize_resize(PlayerSettings& settings) noexcept {
    if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) {
        return;
    }

    settings.set_running_display(display());
}

void Window::toggle_fullscreen() noexcept {
    auto const fullscreen{(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0};
    require_sdl(SDL_SetWindowFullscreen(window_, !fullscreen));
    require_sdl(SDL_SyncWindow(window_));
}

auto Window::configure(WindowDisplaySettings requested) noexcept -> WindowDisplaySettings {
    IOJ_PROFILE_SCOPE("Window::configure");
    bool const fullscreen{requested.mode != GameWindowMode::Windowed};
    require_sdl(SDL_SetWindowFullscreen(window_, fullscreen));
    if (!fullscreen) {
        require_sdl(
            SDL_SetWindowSize(window_, requested.resolution.width, requested.resolution.height));
    }
    require_sdl(SDL_SyncWindow(window_));

    auto const actual{display()};
    require(fullscreen || actual.resolution == requested.resolution,
            "SDL did not apply the requested client size");
    return actual;
}

auto Window::display() const noexcept -> WindowDisplaySettings {
    WindowDisplaySettings actual;
    require_sdl(
        SDL_GetWindowSizeInPixels(window_, &actual.resolution.width, &actual.resolution.height));
    actual.mode = SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN ? GameWindowMode::Borderless
                                                                      : GameWindowMode::Windowed;
    return actual;
}
}
