#pragma once

#include <ioj/vulkan_fwd.h>

namespace ioj {
class Window;

class WindowSurface {
  public:
    WindowSurface() noexcept = default;
    WindowSurface(VkInstance instance, Window const& window) noexcept;

    ~WindowSurface();

    WindowSurface(WindowSurface const&) = delete;
    WindowSurface(WindowSurface&&) noexcept;

    auto operator=(WindowSurface const&) -> WindowSurface& = delete;
    auto operator=(WindowSurface&&) noexcept -> WindowSurface&;

    auto handle() const noexcept -> VkSurfaceKHR { return surface_; }

  private:
    void destroy() noexcept;

    VkInstance instance_{nullptr};
    VkSurfaceKHR surface_{nullptr};
};
}
