#pragma once

#include <ioj/virtual_array.h>
#include <ioj/vulkan_fwd.h>

#include <cstdint>

namespace ioj {
class Renderer {
  public:
    Renderer() noexcept = default;
    Renderer(VkDevice device,
             std::uint32_t queue_family_index,
             VkSwapchainCreateInfoKHR const& info) noexcept;

    ~Renderer();

    Renderer(Renderer const&) = delete;
    Renderer(Renderer&& other) noexcept;

    auto operator=(Renderer const&) -> Renderer& = delete;
    auto operator=(Renderer&& other) noexcept -> Renderer&;

    void draw_frame(VkQueue graphics_queue) noexcept;
  private:
    void record_clear_commands(std::uint32_t image_index) noexcept;
    void destroy() noexcept;

    VkDevice device_{nullptr};
    VkSwapchainKHR swapchain_{nullptr};

    std::uint32_t image_width_{};
    std::uint32_t image_height_{};

    VirtualArray<VkImage> images_;
    VirtualArray<VkImageView> image_views_;

    VkCommandPool command_pool_{nullptr};
    VkCommandBuffer command_buffer_{nullptr};

    VkSemaphore image_available_{nullptr};
    VirtualArray<VkSemaphore> render_finished_;
    VkFence frame_finished_{nullptr};
};
}
