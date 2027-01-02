#include <ioj/renderer.h>

#include <ioj/require.h>
#include <ioj/vulkan.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <utility>

namespace ioj {
Renderer::Renderer(VkDevice device, VkSwapchainCreateInfoKHR const& info) noexcept
    : device_{device} {
    vk_require(vkCreateSwapchainKHR(device_, &info, nullptr, &swapchain_),
               "Failed to create Vulkan swapchain");

    std::uint32_t image_count{};
    vk_require(vkGetSwapchainImagesKHR(device_, swapchain_, &image_count, nullptr),
               "Failed to count swapchain images");
    require(image_count > 0, "Vulkan swapchain contains no images");

    auto const images{images_.add_uninitialised(image_count)};
    vk_require(vkGetSwapchainImagesKHR(device_, swapchain_, &image_count, images.data()),
               "Failed to retrieve swapchain images");

    image_views_.reserve(image_count);
    for (auto const image : images_) {
        VkImageViewCreateInfo view_info{};
        view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_info.image = image;
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = info.imageFormat;
        view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_info.subresourceRange.levelCount = 1;
        view_info.subresourceRange.layerCount = 1;

        VkImageView view{};
        vk_require(vkCreateImageView(device_, &view_info, nullptr, &view),
                   "Failed to create swapchain image view");
        image_views_.push_back(view);
    }
}

Renderer::~Renderer() {
    destroy();
}

Renderer::Renderer(Renderer&& other) noexcept
    : device_{std::exchange(other.device_, VK_NULL_HANDLE)}
    , swapchain_{std::exchange(other.swapchain_, VK_NULL_HANDLE)}
    , images_{std::move(other.images_)}
    , image_views_{std::move(other.image_views_)} {}

auto Renderer::operator=(Renderer&& other) noexcept -> Renderer& {
    if (this != &other) {
        destroy();
        device_ = std::exchange(other.device_, VK_NULL_HANDLE);
        swapchain_ = std::exchange(other.swapchain_, VK_NULL_HANDLE);
        images_ = std::move(other.images_);
        image_views_ = std::move(other.image_views_);
    }
    return *this;
}

void Renderer::destroy() noexcept {
    if (swapchain_) {
        for (auto const view : image_views_) {
            vkDestroyImageView(device_, view, nullptr);
        }
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    }
}
}
