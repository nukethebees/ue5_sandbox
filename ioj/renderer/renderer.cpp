#include <ioj/renderer.h>

#include <ioj/require.h>
#include <ioj/vulkan.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <utility>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#pragma clang diagnostic ignored "-Wioj-union-access"
#endif

namespace ioj {
Renderer::Renderer(VkDevice device,
                   std::uint32_t queue_family_index,
                   VkSwapchainCreateInfoKHR const& info) noexcept
    : device_{device}
    , image_width_{info.imageExtent.width}
    , image_height_{info.imageExtent.height} {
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

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.queueFamilyIndex = queue_family_index;
    vk_require(vkCreateCommandPool(device_, &pool_info, nullptr, &command_pool_),
               "Failed to create renderer command pool");

    VkCommandBufferAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocation.commandPool = command_pool_;
    allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocation.commandBufferCount = 1;
    vk_require(vkAllocateCommandBuffers(device_, &allocation, &command_buffer_),
               "Failed to allocate renderer command buffer");

    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    vk_require(vkCreateSemaphore(device_, &semaphore_info, nullptr, &image_available_),
               "Failed to create image-available semaphore");

    // The GPU can finish clearing image 0 before presentation consumes its semaphore signal
    // If we acquire image 1 next, we signal image 1's semaphore and leave image 0's alone
    auto const semaphores{render_finished_.add_uninitialised(image_count)};
    for (auto& semaphore : semaphores) {
        vk_require(vkCreateSemaphore(device_, &semaphore_info, nullptr, &semaphore),
                   "Failed to create render-finished semaphore");
    }

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vk_require(vkCreateFence(device_, &fence_info, nullptr, &frame_finished_),
               "Failed to create frame fence");
}

Renderer::~Renderer() {
    destroy();
}

Renderer::Renderer(Renderer&& other) noexcept
    : device_{std::exchange(other.device_, VK_NULL_HANDLE)}
    , swapchain_{std::exchange(other.swapchain_, VK_NULL_HANDLE)}
    , image_width_{other.image_width_}
    , image_height_{other.image_height_}
    , images_{std::move(other.images_)}
    , image_views_{std::move(other.image_views_)}
    , command_pool_{std::exchange(other.command_pool_, VK_NULL_HANDLE)}
    , command_buffer_{std::exchange(other.command_buffer_, VK_NULL_HANDLE)}
    , image_available_{std::exchange(other.image_available_, VK_NULL_HANDLE)}
    , render_finished_{std::move(other.render_finished_)}
    , frame_finished_{std::exchange(other.frame_finished_, VK_NULL_HANDLE)} {}

auto Renderer::operator=(Renderer&& other) noexcept -> Renderer& {
    if (this != &other) {
        destroy();
        device_ = std::exchange(other.device_, VK_NULL_HANDLE);
        swapchain_ = std::exchange(other.swapchain_, VK_NULL_HANDLE);

        image_width_ = other.image_width_;
        image_height_ = other.image_height_;

        images_ = std::move(other.images_);
        image_views_ = std::move(other.image_views_);

        command_pool_ = std::exchange(other.command_pool_, VK_NULL_HANDLE);
        command_buffer_ = std::exchange(other.command_buffer_, VK_NULL_HANDLE);

        image_available_ = std::exchange(other.image_available_, VK_NULL_HANDLE);
        render_finished_ = std::move(other.render_finished_);
        frame_finished_ = std::exchange(other.frame_finished_, VK_NULL_HANDLE);
    }
    return *this;
}

void Renderer::draw_frame(VkQueue graphics_queue) noexcept {
    constexpr std::uint32_t fence_count{1};
    vk_require(vkWaitForFences(device_, fence_count, &frame_finished_, VK_TRUE, UINT64_MAX),
               "Failed to wait for previous frame");

    constexpr std::uint64_t acquire_without_waiting{0};

    VkAcquireNextImageInfoKHR acquire_info{};
    acquire_info.sType = VK_STRUCTURE_TYPE_ACQUIRE_NEXT_IMAGE_INFO_KHR;
    acquire_info.swapchain = swapchain_;
    acquire_info.timeout = acquire_without_waiting;
    acquire_info.semaphore = image_available_;
    acquire_info.deviceMask = 1;

    std::uint32_t image_index{};
    auto const acquire_result{vkAcquireNextImage2KHR(device_, &acquire_info, &image_index)};
    if (acquire_result == VK_NOT_READY || acquire_result == VK_TIMEOUT ||
        acquire_result == VK_ERROR_OUT_OF_DATE_KHR) {
        return;
    }
    if (acquire_result != VK_SUBOPTIMAL_KHR) {
        vk_require(acquire_result, "Failed to acquire swapchain image");
    }

    vk_require(vkResetCommandPool(device_, command_pool_, 0), "Failed to reset frame command pool");
    record_clear_commands(image_index);

    VkSemaphoreSubmitInfo wait_for_image{};
    wait_for_image.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    wait_for_image.semaphore = image_available_;
    wait_for_image.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkCommandBufferSubmitInfo recorded_commands{};
    recorded_commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    recorded_commands.commandBuffer = command_buffer_;
    recorded_commands.deviceMask = 1;

    VkSemaphoreSubmitInfo signal_render_finished{};
    signal_render_finished.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signal_render_finished.semaphore = render_finished_[image_index];
    signal_render_finished.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

    VkSubmitInfo2 submission{};
    submission.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submission.waitSemaphoreInfoCount = 1;
    submission.pWaitSemaphoreInfos = &wait_for_image;
    submission.commandBufferInfoCount = 1;
    submission.pCommandBufferInfos = &recorded_commands;
    submission.signalSemaphoreInfoCount = 1;
    submission.pSignalSemaphoreInfos = &signal_render_finished;

    // Acquisition can skip a frame
    // Reset the fence only when we have work to submit
    vk_require(vkResetFences(device_, 1, &frame_finished_), "Failed to reset frame fence");
    vk_require(vkQueueSubmit2(graphics_queue, 1, &submission, frame_finished_),
               "Failed to submit frame");

    VkPresentInfoKHR present_info{};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &render_finished_[image_index];
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &swapchain_;
    present_info.pImageIndices = &image_index;

    auto const present_result{vkQueuePresentKHR(graphics_queue, &present_info)};
    if (present_result != VK_SUBOPTIMAL_KHR && present_result != VK_ERROR_OUT_OF_DATE_KHR) {
        vk_require(present_result, "Failed to present frame");
    }
}

void Renderer::destroy() noexcept {
    if (device_) {
        vk_require(vkDeviceWaitIdle(device_), "Failed to wait for GPU before renderer teardown");

        vkDestroyFence(device_, frame_finished_, nullptr);

        for (auto const semaphore : render_finished_) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }

        vkDestroySemaphore(device_, image_available_, nullptr);
    }

    if (command_pool_) {
        vkDestroyCommandPool(device_, command_pool_, nullptr);
    }

    if (swapchain_) {
        for (auto const view : image_views_) {
            vkDestroyImageView(device_, view, nullptr);
        }
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    }
}

void Renderer::record_clear_commands(std::uint32_t image_index) noexcept {
    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk_require(vkBeginCommandBuffer(command_buffer_, &begin_info),
               "Failed to begin frame command buffer");

    VkImageMemoryBarrier2 prepare_for_clear{};
    prepare_for_clear.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    prepare_for_clear.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    prepare_for_clear.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    prepare_for_clear.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    // Allow old contents to be discarded
    prepare_for_clear.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    prepare_for_clear.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    prepare_for_clear.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    prepare_for_clear.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    prepare_for_clear.image = images_[image_index];
    prepare_for_clear.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    prepare_for_clear.subresourceRange.levelCount = 1;
    prepare_for_clear.subresourceRange.layerCount = 1;

    VkDependencyInfo image_transition{};
    image_transition.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    image_transition.imageMemoryBarrierCount = 1;
    image_transition.pImageMemoryBarriers = &prepare_for_clear;
    vkCmdPipelineBarrier2(command_buffer_, &image_transition);

    VkRenderingAttachmentInfo colour_attachment{};
    colour_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colour_attachment.imageView = image_views_[image_index];
    colour_attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colour_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colour_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    constexpr VkClearValue background_colour{
        .color = {.float32 = {0.02f, 0.05f, 0.15f, 1.0f}},
    };
    colour_attachment.clearValue = background_colour;

    VkRenderingInfo rendering_info{};
    rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea.extent = {image_width_, image_height_};
    rendering_info.layerCount = 1;
    rendering_info.colorAttachmentCount = 1;
    rendering_info.pColorAttachments = &colour_attachment;

    vkCmdBeginRendering(command_buffer_, &rendering_info);
    vkCmdEndRendering(command_buffer_);

    auto prepare_for_present{prepare_for_clear};
    prepare_for_present.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    prepare_for_present.dstStageMask = VK_PIPELINE_STAGE_2_NONE;
    prepare_for_present.dstAccessMask = VK_ACCESS_2_NONE;
    prepare_for_present.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    prepare_for_present.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    image_transition.pImageMemoryBarriers = &prepare_for_present;

    vkCmdPipelineBarrier2(command_buffer_, &image_transition);

    vk_require(vkEndCommandBuffer(command_buffer_), "Failed to end frame command buffer");
}
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
