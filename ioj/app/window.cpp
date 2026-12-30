#include "app/window.h"

#include "app/ioj_to_unreal_messages.h"
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/host/messages.h>
#include <ioj/paths.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <cstdio>
#include <expected>
#include <format>
#include <print>
#include <spanstream>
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
    : window_{std::exchange(other.window_, nullptr)}
    , floating_position_{other.floating_position_} {}

auto Window::create() -> std::expected<Window, std::string> {
    IOJ_PROFILE_SCOPE("Window::create");
    Window result{SDL_CreateWindow("Isle of Jebbers",
                                   startup_size.width,
                                   startup_size.height,
                                   SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE)};
    if (!result.window_) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    return result;
}

auto Window::desktop_resolution() const -> std::expected<ScreenResolution, std::string> {
    auto const* mode{SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_))};
    if (!mode) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    return ScreenResolution{mode->w, mode->h};
}

auto Window::restore_position(FileManager const& files,
                              FileId position_file,
                              WindowPosition requested) -> PlatformResult {
    if (requested == WindowPosition{}) {
        FrameArray<char> buffer;
        auto const contents{files.read(position_file, buffer)};
        if (!contents) {
            if (!is_missing(contents.error())) {
                std::println(stderr,
                             "Cannot read {}: {} failed (Windows error {})",
                             files.path(position_file),
                             contents.error().operation,
                             contents.error().code);
            }
            return {};
        }

        std::ispanstream input{buffer.view()};
        if (!(input >> requested.x >> requested.y) || !(input >> std::ws).eof()) {
            std::println(stderr, "Invalid window coordinates in {}", files.path(position_file));
            return {};
        }
    }

    if (!SDL_SetWindowPosition(window_, requested.x, requested.y) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    return {};
}

auto Window::save_position(FileManager& files, FileId position_file) -> PlatformResult {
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

    auto const path{files.path(position_file)};
    return files.create_directories(files.register_path(paths::parent(path)))
        .and_then([&] {
            return files.write(position_file,
                               std::format("{} {}\n", floating_position_.x, floating_position_.y));
        })
        .transform_error([path](FileError error) {
            return std::format(
                "{}: {} failed (Windows error {})", path, error.operation, error.code);
        });
}

auto Window::show(PlayerSettings& settings, host::IojToUnrealMessages& ioj_to_unreal)
    -> PlatformResult {
    if (!SDL_ShowWindow(window_) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    settings.set_running_display(*actual);
    return synchronize(ioj_to_unreal, host::ViewportOperation::Show, actual->resolution);
}

auto Window::synchronize_resize(PlayerSettings& settings, host::IojToUnrealMessages& ioj_to_unreal)
    -> PlatformResult {
    if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) {
        return {};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    settings.set_running_display(*actual);
    return synchronize(ioj_to_unreal, host::ViewportOperation::Resize, actual->resolution);
}

auto Window::toggle_fullscreen() -> PlatformResult {
    auto const fullscreen{(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0};
    if (!SDL_SetWindowFullscreen(window_, !fullscreen) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    return {};
}

auto Window::configure(WindowDisplaySettings requested)
    -> std::expected<WindowDisplaySettings, std::string> {
    IOJ_PROFILE_SCOPE("Window::configure");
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

auto Window::synchronize(host::IojToUnrealMessages& ioj_to_unreal,
                         host::ViewportOperation operation,
                         ScreenResolution resolution) -> PlatformResult {
    int x{};
    int y{};
    if (!SDL_GetWindowPosition(window_, &x, &y)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    if (!(SDL_GetWindowFlags(window_) &
          (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED))) {
        floating_position_ = {x, y};
    }

    ioj_to_unreal.update_viewport({operation, x, y, resolution});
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
