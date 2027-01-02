#include <ioj/gpu_device.h>

#include <ioj/frame_array.h>
#include <ioj/require.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <optional>
#include <utility>

namespace ioj {
auto select_physical_device(VkInstance instance) noexcept -> VkPhysicalDevice {
    FrameArray<VkPhysicalDevice> devices;
    std::uint32_t count{};
    VkResult result{};

    do {
        result = vkEnumeratePhysicalDevices(instance, &count, nullptr);
        require(result == VK_SUCCESS, "Failed to count Vulkan physical devices");

        if (count == 0) {
            return VK_NULL_HANDLE;
        }

        devices.resize(count);
        result = vkEnumeratePhysicalDevices(instance, &count, devices.data());
    } while (result == VK_INCOMPLETE);

    require(result == VK_SUCCESS, "Failed to enumerate Vulkan physical devices");

    for (std::uint32_t i{}; i < count; ++i) {
        VkPhysicalDeviceProperties2 query{};
        query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;

        vkGetPhysicalDeviceProperties2(devices[i], &query);
        auto const& properties{query.properties};

        if (properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
            properties.apiVersion < VK_API_VERSION_1_4) {
            continue;
        }

        return devices[i];
    }

    return VK_NULL_HANDLE;
}

auto find_queue_family(VkPhysicalDevice device, VkSurfaceKHR surface) noexcept
    -> std::optional<std::uint32_t> {
    std::uint32_t count{};
    vkGetPhysicalDeviceQueueFamilyProperties2(device, &count, nullptr);

    FrameArray<VkQueueFamilyProperties2> families;
    families.resize(count);
    for (auto& family : families) {
        family = {};
        family.sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2;
    }
    vkGetPhysicalDeviceQueueFamilyProperties2(device, &count, families.data());

    constexpr VkQueueFlags required{VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT};
    for (std::uint32_t i{}; i < count; ++i) {
        if ((families[i].queueFamilyProperties.queueFlags & required) != required) {
            continue;
        }

        // surface can be null in headless
        if (surface) {
            VkBool32 supported{};
            auto const result{vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &supported)};
            require(result == VK_SUCCESS, "Failed to query Vulkan presentation support");

            if (!supported) {
                continue;
            }
        }

        return i;
    }

    return std::nullopt;
}

GpuDevice::~GpuDevice() {
    vkDestroyDevice(device_, nullptr);
}

GpuDevice::GpuDevice(GpuDevice&& other) noexcept
    : device_{std::exchange(other.device_, nullptr)}
    , queue_{std::exchange(other.queue_, nullptr)} {}

auto GpuDevice::operator=(GpuDevice&& other) noexcept -> GpuDevice& {
    if (this != &other) {
        vkDestroyDevice(device_, nullptr);
        device_ = std::exchange(other.device_, nullptr);
        queue_ = std::exchange(other.queue_, nullptr);
    }
    return *this;
}

void GpuDevice::create(VkPhysicalDevice physical_device,
                       std::uint32_t queue_family_index,
                       VkSurfaceKHR surface) noexcept {
    require(device_ == nullptr, "GPU device already created");

    constexpr float priority{1.0f};

    VkDeviceQueueCreateInfo queue_info{
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .pNext = {},
        .flags = {},
        .queueFamilyIndex = queue_family_index,
        .queueCount = 1,
        .pQueuePriorities = &priority,
    };

    constexpr char const* swapchain_extension{VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    VkPhysicalDeviceVulkan13Features features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features.dynamicRendering = VK_TRUE;
    features.synchronization2 = VK_TRUE;

    VkDeviceCreateInfo info{};

    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.pNext = &features;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue_info;

    if (surface) {
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = &swapchain_extension;
    }

    auto const result{vkCreateDevice(physical_device, &info, nullptr, &device_)};
    require(result == VK_SUCCESS, "Failed to create Vulkan logical device");

    VkDeviceQueueInfo2 const lookup{
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_INFO_2,
        .pNext = nullptr,
        .flags = queue_info.flags,
        .queueFamilyIndex = queue_family_index,
        .queueIndex = 0,
    };
    vkGetDeviceQueue2(device_, &lookup, &queue_);
}
}
