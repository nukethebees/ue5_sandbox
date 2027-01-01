#include <ioj/renderer.h>

#include <ioj/require.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

namespace ioj {
namespace {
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

    VkInstance instance{};
    auto const result{vkCreateInstance(&info, nullptr, &instance)};
    require(result == VK_SUCCESS, "Failed to create Vulkan instance");

    return instance;
}
}

Renderer::Renderer(SDL_Window& window) noexcept
    : instance_{create_instance()} {
    auto const success{SDL_Vulkan_CreateSurface(&window, instance_, nullptr, &surface_)};
    require(success, SDL_GetError());
}

Renderer::~Renderer() {
    SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
    vkDestroyInstance(instance_, nullptr);
}
}
