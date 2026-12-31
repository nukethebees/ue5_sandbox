#include "app/window.h"

#include "app/application_errors.h"
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <charconv>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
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
    : window_{std::exchange(other.window_, nullptr)}
    , floating_position_{other.floating_position_} {}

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

namespace {
auto read_coordinate(std::string_view& input, int& coordinate) noexcept -> bool {
    auto const start{input.find_first_not_of(" \t\n\r\f\v")};
    if (start == std::string_view::npos) {
        return false;
    }
    input.remove_prefix(start);
    if (input.front() == '+') {
        input.remove_prefix(1);
        if (input.empty() || input.front() == '-') {
            return false;
        }
    }

    auto const parsed{std::from_chars(input.data(), input.data() + input.size(), coordinate)};
    if (parsed.ec != std::errc{}) {
        return false;
    }
    input.remove_prefix(static_cast<std::size_t>(parsed.ptr - input.data()));
    return true;
}
}

auto Window::restore_position(FileManager const& files,
                              FileId position_file,
                              WindowPosition requested,
                              ApplicationErrors& errors) noexcept -> std::optional<ErrorHandle> {
    if (requested == WindowPosition{}) {
        auto const path{files.path(position_file)};
        FrameArray<char> buffer;
        auto const contents{files.read(position_file, buffer)};
        if (!contents) {
            if (!is_missing(contents.error())) {
                auto const operation{contents.error().operation};
                buffer.resize_uninitialised(
                    static_cast<FrameArray<char>::size_type>(path.size() + operation.size() + 64));
                std::snprintf(buffer.data(),
                              buffer.size(),
                              "Cannot read %.*s: %.*s failed (Windows error %u)",
                              static_cast<int>(path.size()),
                              path.data(),
                              static_cast<int>(operation.size()),
                              operation.data(),
                              contents.error().code);
                errors.warn(ApplicationErrorKind::LoadSettings, buffer.data());
            }
            return {};
        }

        auto input{*contents};
        if (!read_coordinate(input, requested.x) || !read_coordinate(input, requested.y) ||
            input.find_first_not_of(" \t\n\r\f\v") != std::string_view::npos) {
            buffer.resize_uninitialised(static_cast<FrameArray<char>::size_type>(path.size() + 32));
            std::snprintf(buffer.data(),
                          buffer.size(),
                          "Invalid window coordinates in %.*s",
                          static_cast<int>(path.size()),
                          path.data());
            errors.warn(ApplicationErrorKind::LoadSettings, buffer.data());
            return {};
        }
    }

    if (!SDL_SetWindowPosition(window_, requested.x, requested.y) || !SDL_SyncWindow(window_)) {
        return errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError());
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

auto Window::show(PlayerSettings& settings) -> PlatformResult {
    if (!SDL_ShowWindow(window_) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::string{actual.error()}};
    }
    settings.set_running_display(*actual);
    return update_position();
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
    return update_position();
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

auto Window::update_position() -> PlatformResult {
    int x{};
    int y{};
    if (!SDL_GetWindowPosition(window_, &x, &y)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    if (!(SDL_GetWindowFlags(window_) &
          (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED))) {
        floating_position_ = {x, y};
    }
    return {};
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
