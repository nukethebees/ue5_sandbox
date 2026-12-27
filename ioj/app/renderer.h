#pragma once

#include "app/application_errors.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>

struct ImDrawData;

namespace ioj {
struct FrameTimings;
struct RigidTransform3f;

namespace sim {
struct LevelSim;
}

enum class FrameStatus : std::uint8_t { Skipped, Submitted };
using FrameResult = std::expected<FrameStatus, ErrorHandle>;

class Renderer {
  public:
    Renderer();
    ~Renderer();
    Renderer(Renderer const&) = delete;
    auto operator=(Renderer const&) -> Renderer& = delete;

    auto initialize(SDL_Window& window,
                    std::filesystem::path const& executable_directory,
                    ApplicationErrors& errors) -> ApplicationResult;
    auto render(SDL_Window& window,
                sim::LevelSim const* simulation,
                RigidTransform3f const& camera,
                ImDrawData* draw_data,
                FrameTimings& sample,
                ApplicationErrors& errors) -> FrameResult;
    void shutdown(SDL_Window& window);

  private:
    struct Geometry;
    static constexpr unsigned group_size{8};

    SDL_GPUDevice* device_{};
    SDL_GPUComputePipeline* pipeline_{};
    SDL_GPUTexture* output_{};
    std::unique_ptr<Geometry> geometry_;
};
}
