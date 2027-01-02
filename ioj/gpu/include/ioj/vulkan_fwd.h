// VulkanFwd.h
#pragma once

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-pascal-case"
#endif

using VkInstance = struct VkInstance_T*;
using VkSurfaceKHR = struct VkSurfaceKHR_T*;
using VkPhysicalDevice = struct VkPhysicalDevice_T*;
using VkDevice = struct VkDevice_T*;
using VkQueue = struct VkQueue_T*;
using VkSwapchainKHR = struct VkSwapchainKHR_T*;
struct VkSwapchainCreateInfoKHR;

using VkImage = struct VkImage_T*;
using VkImageView = struct VkImageView_T*;

using VkCommandPool = struct VkCommandPool_T*;
using VkCommandBuffer = struct VkCommandBuffer_T*;

using VkSemaphore = struct VkSemaphore_T*;
using VkFence = struct VkFence_T*;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
