#include <ioj/renderer.h>

#include <ioj/require.h>

#include <vulkan/vulkan.h>

#include <utility>

namespace ioj {
Renderer::Renderer(VkDevice device, VkSwapchainCreateInfoKHR const& info) noexcept
    : device_{device} {
    auto const result{vkCreateSwapchainKHR(device_, &info, nullptr, &swapchain_)};
    require(result == VK_SUCCESS, "Failed to create Vulkan swapchain");
}

Renderer::~Renderer() {
    destroy();
}

Renderer::Renderer(Renderer&& other) noexcept
    : device_{std::exchange(other.device_, VK_NULL_HANDLE)}
    , swapchain_{std::exchange(other.swapchain_, VK_NULL_HANDLE)} {}

auto Renderer::operator=(Renderer&& other) noexcept -> Renderer& {
    if (this != &other) {
        destroy();
        device_ = std::exchange(other.device_, VK_NULL_HANDLE);
        swapchain_ = std::exchange(other.swapchain_, VK_NULL_HANDLE);
    }
    return *this;
}

void Renderer::destroy() noexcept {
    if (swapchain_) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    }
}
}
