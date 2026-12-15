#include "app/native_endpoint.h"
#include "app/window.h"
#include <ioj/files.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <cassert>
#include <cstdio>
#include <expected>
#include <format>
#include <print>
#include <sstream>
#include <system_error>
#include <utility>

namespace ioj {
static_assert(WindowPosition::automatic == SDL_WINDOWPOS_UNDEFINED);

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
    if (flags & SDL_WINDOW_HIDDEN) {
        return {};
    }

    if (preview_) {
        if (preview_->flags & SDL_WINDOW_FULLSCREEN) {
            return {};
        }
        floating_position_ = {preview_->floating.x, preview_->floating.y};
    } else if (flags & SDL_WINDOW_FULLSCREEN) {
        return {};
    } else if (!(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED)) &&
               !SDL_GetWindowPosition(window_, &floating_position_.x, &floating_position_.y)) {
        return std::unexpected{std::string{SDL_GetError()}};
    }

    if (floating_position_ == WindowPosition{}) {
        return {};
    }
    return write_text_file_atomically(
        position_file_, std::format("{} {}\n", floating_position_.x, floating_position_.y));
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
    if (!preview_ && !(SDL_GetWindowFlags(window_) &
                       (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED))) {
        floating_position_ = {x, y};
    }

    queue_activations(endpoint);
    endpoint.update_viewport({operation, x, y, actual->resolution});
    return {};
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
