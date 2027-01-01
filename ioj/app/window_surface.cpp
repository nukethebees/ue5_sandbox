#include "window_surface.h"

#include "sdl.h"
#include "window.h"

#include <SDL3/SDL_vulkan.h>

#include <utility>

namespace ioj {
WindowSurface::WindowSurface(VkInstance instance, Window const& window) noexcept
    : instance_{instance} {
    require_sdl(SDL_Vulkan_CreateSurface(window.sdl_window(), instance_, nullptr, &surface_));
}
WindowSurface::~WindowSurface() {
    destroy();
}

WindowSurface::WindowSurface(WindowSurface&& other) noexcept
    : instance_{std::exchange(other.instance_, nullptr)}
    , surface_{std::exchange(other.surface_, nullptr)} {}

auto WindowSurface::operator=(WindowSurface&& other) noexcept -> WindowSurface& {
    if (this != &other) {
        destroy();

        instance_ = std::exchange(other.instance_, nullptr);
        surface_ = std::exchange(other.surface_, nullptr);
    }
    return *this;
}

void WindowSurface::destroy() noexcept {
    if (instance_ && surface_) {
        SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
    }
}
}
