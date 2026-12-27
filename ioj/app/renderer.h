#pragma once

#include "app/application_errors.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <filesystem>

struct ImDrawData;

namespace ioj {
class Renderer {
  public:
    Renderer() = default;
    Renderer(Renderer const&) = delete;
    auto operator=(Renderer const&) -> Renderer& = delete;

    auto initialize(SDL_Window& window,
                    std::filesystem::path const& executable_directory,
                    ApplicationErrors& errors) -> ApplicationResult;
    auto render(SDL_Window& window, ImDrawData* draw_data, ApplicationErrors& errors)
        -> ApplicationResult;
    void shutdown(SDL_Window& window);

  private:
    static constexpr unsigned group_size{8};

    SDL_GPUDevice* device_{};
    SDL_GPUComputePipeline* pipeline_{};
    SDL_GPUTexture* output_{};
};
}
