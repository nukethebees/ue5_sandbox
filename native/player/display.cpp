#include "player/native_endpoint.h"
#include "player/window.h"
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <cassert>
#include <expected>
#include <utility>

namespace ioj {
auto Window::display() const -> std::expected<WindowDisplaySettings, std::string> {
    WindowDisplaySettings actual;
    if (!SDL_GetWindowSizeInPixels(window_, &actual.resolution.width, &actual.resolution.height)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    actual.mode = SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN ? GameWindowMode::Borderless
                                                                      : GameWindowMode::Windowed;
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
    queue_activations(endpoint);
    endpoint.update_viewport({operation, x, y, actual->resolution});
    return {};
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

auto Window::preview(WindowDisplaySettings requested, host::NativeEndpoint& endpoint)
    -> PlatformResult {
    Preview previous{.flags = SDL_GetWindowFlags(window_)};
    if ((previous.flags & SDL_WINDOW_MAXIMIZED) != 0 &&
        (!SDL_RestoreWindow(window_) || !SDL_SyncWindow(window_))) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    if (!SDL_GetWindowPosition(window_, &previous.floating.x, &previous.floating.y) ||
        !SDL_GetWindowSize(window_, &previous.floating.w, &previous.floating.h)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    preview_ = previous;
    auto actual{configure(requested)};
    if (!actual) {
        return std::unexpected{std::move(actual.error())};
    }
    preview_->requested = *actual;
    return synchronize(endpoint, host::ViewportOperation::Preview);
}

void Window::keep_preview(PlayerSettings& settings) {
    if (preview_) {
        settings.set_running_display(preview_->requested);
        preview_.reset();
        update_placement(true);
    }
}

auto Window::verify_preview() const -> PlatformResult {
    if (preview_) {
        auto actual{display()};
        if (!actual) {
            return std::unexpected{std::move(actual.error())};
        }
        if (actual->mode != preview_->requested.mode ||
            actual->resolution != preview_->requested.resolution) {
            return std::unexpected{"The display changed during confirmation"};
        }
    }
    return {};
}

auto Window::revert_preview(host::NativeEndpoint& endpoint, host::ViewportOperation operation)
    -> PlatformResult {
    assert(preview_);
    auto const& previous{*preview_};
    auto const fullscreen{(previous.flags & SDL_WINDOW_FULLSCREEN) != 0};
    auto const maximized{(previous.flags & SDL_WINDOW_MAXIMIZED) != 0};
    if (!SDL_SetWindowFullscreen(window_, fullscreen) ||
        (!fullscreen &&
         (!SDL_SetWindowSize(window_, previous.floating.w, previous.floating.h) ||
          !SDL_SetWindowPosition(window_, previous.floating.x, previous.floating.y))) ||
        (maximized && !SDL_MaximizeWindow(window_)) || !SDL_SyncWindow(window_)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }
    return synchronize(endpoint, operation);
}
}
