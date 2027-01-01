#pragma once

#include <vulkan/vulkan.h>

struct SDL_Window;

namespace ioj {
class Renderer {
  public:
    explicit Renderer(SDL_Window& window) noexcept;
    ~Renderer();

    Renderer(Renderer const&) = delete;
    auto operator=(Renderer const&) -> Renderer& = delete;

  private:
    [[maybe_unused]] VkInstance instance_{};
    [[maybe_unused]] VkSurfaceKHR surface_{};
};
}
