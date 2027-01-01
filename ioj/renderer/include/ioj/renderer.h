#pragma once

#include "vulkan_fwd.h"

struct SDL_Window;

namespace ioj {
class Renderer {
  public:
    explicit Renderer(SDL_Window& window) noexcept;
    ~Renderer();

    Renderer(Renderer const&) = delete;
    auto operator=(Renderer const&) -> Renderer& = delete;

  private:
    VkInstance instance_{};
    [[maybe_unused]] VkSurfaceKHR surface_{};
};
}
