#pragma once

#include <ioj/vulkan_fwd.h>

namespace ioj {
class Renderer {
  public:
    Renderer() noexcept = default;
    Renderer(VkDevice device, VkSwapchainCreateInfoKHR const& info) noexcept;

    ~Renderer();

    Renderer(Renderer const&) = delete;
    Renderer(Renderer&& other) noexcept;

    auto operator=(Renderer const&) -> Renderer& = delete;
    auto operator=(Renderer&& other) noexcept -> Renderer&;

  private:
    void destroy() noexcept;

    VkDevice device_{};
    VkSwapchainKHR swapchain_{};
};
}
