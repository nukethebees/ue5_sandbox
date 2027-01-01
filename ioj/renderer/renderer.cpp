#include <ioj/renderer.h>

#include <ioj/require.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_vulkan.h>

namespace ioj {
namespace {
[[maybe_unused]]
auto create_instance() noexcept -> VkInstance {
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

    constexpr VkAllocationCallbacks* allocator{nullptr};

    VkInstance instance{};
    auto const result{vkCreateInstance(&info, allocator, &instance)};
    require(result == VK_SUCCESS, "Failed to create Vulkan instance");

    return instance;
}
}

Renderer::Renderer([[maybe_unused]] SDL_Window& window) noexcept {}
Renderer::~Renderer() = default;
}
