#include "player/window.h"

#include "player/native_endpoint.h"
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
auto visible_on_display(SDL_Point position, std::int64_t width, std::int64_t height) -> bool {
    int count{};
    std::unique_ptr<SDL_DisplayID[], decltype(&SDL_free)> const displays{SDL_GetDisplays(&count),
                                                                         SDL_free};
    for (int i{}; i < count; ++i) {
        SDL_Rect area{};
        if (SDL_GetDisplayUsableBounds(displays[i], &area) &&
            static_cast<std::int64_t>(position.x) < static_cast<std::int64_t>(area.x) + area.w &&
            static_cast<std::int64_t>(position.x) + width > area.x &&
            static_cast<std::int64_t>(position.y) < static_cast<std::int64_t>(area.y) + area.h &&
            static_cast<std::int64_t>(position.y) + height > area.y) {
            return true;
        }
    }
    return false;
}
}

Window::~Window() {
    if (window_) {
        SDL_DestroyWindow(window_);
    }
}

Window::Window(Window&& other) noexcept
    : activations_{std::move(other.activations_)}
    , preview_{std::exchange(other.preview_, {})}
    , placement_{std::move(other.placement_)}
    , window_{std::exchange(other.window_, nullptr)}
    , supported_resolutions_{std::move(other.supported_resolutions_)} {}

auto Window::operator=(Window&& other) noexcept -> Window& {
    if (this != &other) {
        Window previous{std::move(*this)};
        window_ = std::exchange(other.window_, nullptr);
        activations_ = std::move(other.activations_);
        preview_ = std::exchange(other.preview_, {});
        placement_ = std::move(other.placement_);
        supported_resolutions_ = std::move(other.supported_resolutions_);
    }
    return *this;
}

auto Window::create() -> std::expected<Window, std::string> {
    Window result{
        SDL_CreateWindow("Isle of Jebbers",
                         startup_size.width,
                         startup_size.height,
                         SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY)};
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

void Window::set_placement(std::filesystem::path const& local_config_directory,
                           std::optional<SDL_Point> position,
                           bool const remember) {
    placement_.requested = position;
    if (remember) {
        placement_.file = local_config_directory / "main-window.txt";
    } else {
        placement_.file.clear();
    }
}

auto Window::place_window() -> PlatformResult {
    int top{};
    int left{};
    int bottom{};
    int right{};
    if (!SDL_GetWindowBordersSize(window_, &top, &left, &bottom, &right)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    SDL_Point position{};
    if (placement_.requested) {
        position = *placement_.requested;
    } else if (!placement_.file.empty()) {
        int width{};
        int height{};
        if (!SDL_GetWindowSize(window_, &width, &height)) {
            return std::unexpected{std::string{SDL_GetError()}};
        }
        SDL_Point saved{};
        std::ifstream input{placement_.file};
        if (input >> saved.x >> saved.y && (input >> std::ws).eof() &&
            visible_on_display(saved,
                               static_cast<std::int64_t>(width) + left + right,
                               static_cast<std::int64_t>(height) + top + bottom)) {
            placement_.last_normal = saved;
            position = saved;
        }
    }

    auto const set_frame_position = [&](int border_left, int border_top) -> PlatformResult {
        auto const client_x{static_cast<std::int64_t>(position.x) + border_left};
        auto const client_y{static_cast<std::int64_t>(position.y) + border_top};
        if (!std::in_range<int>(client_x) || !std::in_range<int>(client_y)) {
            return std::unexpected{"Main window position exceeds the SDL coordinate range"};
        }
        if (!SDL_SetWindowPosition(
                window_, static_cast<int>(client_x), static_cast<int>(client_y))) {
            return std::unexpected{std::string{SDL_GetError()}};
        }
        return {};
    };
    if (auto result{set_frame_position(left, top)}; !result) {
        return result;
    }
    // Moving to a monitor with a different DPI can change the native frame thickness.
    int new_top{};
    int new_left{};
    if (!SDL_SyncWindow(window_) ||
        !SDL_GetWindowBordersSize(window_, &new_top, &new_left, nullptr, nullptr)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    if (new_top != top || new_left != left) {
        return set_frame_position(new_left, new_top);
    }
    return {};
}

void Window::capture_placement() {
    constexpr auto excluded{SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED |
                            SDL_WINDOW_FULLSCREEN};
    if (placement_.file.empty() || preview_ || (SDL_GetWindowFlags(window_) & excluded)) {
        return;
    }
    SDL_Point position{};
    int top{};
    int left{};
    if (!SDL_GetWindowPosition(window_, &position.x, &position.y) ||
        !SDL_GetWindowBordersSize(window_, &top, &left, nullptr, nullptr)) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Could not read the main window position: %s",
                    SDL_GetError());
        return;
    }
    position.x -= left;
    position.y -= top;
    if (placement_.last_normal && placement_.last_normal->x == position.x &&
        placement_.last_normal->y == position.y) {
        return;
    }
    placement_.last_normal = position;
    placement_.save_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{250};
}

void Window::write_placement() {
    if (!placement_.save_deadline) {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(placement_.file.parent_path(), error);
    std::ofstream output{placement_.file};
    auto const position{*placement_.last_normal};
    if (!(output << position.x << ' ' << position.y << '\n')) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not save main window position.");
    }
    placement_.save_deadline.reset();
}

void Window::update_placement(bool const viewport_changed) {
    if (!placement_.last_normal) {
        return;
    }

    if (viewport_changed) {
        capture_placement();
    }
    if (placement_.save_deadline && std::chrono::steady_clock::now() >= *placement_.save_deadline) {
        write_placement();
    }
}

void Window::finish_placement() {
    if (!placement_.last_normal) {
        return;
    }

    capture_placement();
    write_placement();
}

auto Window::show(PlayerSettings& settings, host::NativeEndpoint& endpoint) -> PlatformResult {
    bool const windowed{!(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN)};
    if (windowed) {
        if (auto result{place_window()}; !result) {
            return result;
        }
    }

    if (!SDL_ShowWindow(window_) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    auto actual{display()};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    settings.set_running_display(*actual);
    if (windowed) {
        capture_placement();
    }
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
