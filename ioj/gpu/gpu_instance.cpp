#include <ioj/gpu_instance.h>

#include <ioj/require.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <span>
#include <utility>

namespace ioj {
GpuInstance::GpuInstance(ExtensionsView extensions) noexcept {
    std::uint32_t extension_count{static_cast<std::uint32_t>(extensions.size())};

    VkApplicationInfo const application{
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pNext = {},
        .pApplicationName = "Isle of Jebbers",
        .applicationVersion = {},
        .pEngineName = {},
        .engineVersion = {},
        .apiVersion = VK_API_VERSION_1_4,
    };

    VkInstanceCreateInfo const info{
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = {},
        .flags = {},
        .pApplicationInfo = &application,
        .enabledLayerCount = {},
        .ppEnabledLayerNames = {},
        .enabledExtensionCount = extension_count,
        .ppEnabledExtensionNames = extensions.data(),
    };

    auto const result{vkCreateInstance(&info, nullptr, &instance_)};
    require(result == VK_SUCCESS, "Failed to create Vulkan instance");
}

GpuInstance::~GpuInstance() {
    vkDestroyInstance(instance_, nullptr);
}

GpuInstance::GpuInstance(GpuInstance&& other) noexcept
    : instance_{std::exchange(other.instance_, nullptr)} {}

auto GpuInstance::operator=(GpuInstance&& other) noexcept -> GpuInstance& {
    if (this != &other) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = std::exchange(other.instance_, nullptr);
    }
    return *this;
}
}
