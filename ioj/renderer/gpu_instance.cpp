#include <ioj/gpu_instance.h>

#include <ioj/require.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#include <utility>

namespace ioj {
GpuInstance::GpuInstance() noexcept {
    Uint32 extension_count{};
    auto const extensions{SDL_Vulkan_GetInstanceExtensions(&extension_count)};
    require(extensions != nullptr, SDL_GetError());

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
        .ppEnabledExtensionNames = extensions,
    };

    auto const result{vkCreateInstance(&info, nullptr, &instance_)};
    require(result == VK_SUCCESS, "Failed to create Vulkan instance");
}

GpuInstance::~GpuInstance() {
    if (instance_) {
        vkDestroyInstance(instance_, nullptr);
    }
}

GpuInstance::GpuInstance(GpuInstance&& other) noexcept
    : instance_{std::exchange(other.instance_, nullptr)} {}

auto GpuInstance::operator=(GpuInstance&& other) noexcept -> GpuInstance& {
    if (this != &other) {
        if (instance_) {
            vkDestroyInstance(instance_, nullptr);
        }
        instance_ = std::exchange(other.instance_, nullptr);
    }
    return *this;
}
}
