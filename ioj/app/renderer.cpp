#include "app/renderer.h"

#include "app/application_work.h"
#include "app/window.h"
#include <ioj/files.h>

#include <backends/imgui_impl_sdlgpu3.h>
#include <imgui.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <expected>
#include <format>
#include <memory>
#include <string_view>

namespace ioj {
namespace {
auto gpu_error(ApplicationErrors& errors, std::string_view operation) -> ApplicationResult {
    return std::unexpected{
        errors.add(ApplicationError::Render, std::format("{}: {}", operation, SDL_GetError()))};
}

auto pass_error(SDL_GPUCommandBuffer* commands,
                ApplicationErrors& errors,
                std::string_view operation) -> ApplicationResult {
    // Once the swapchain texture is acquired, even a failed frame must be submitted.
    auto failure{gpu_error(errors, operation)};
    if (!SDL_SubmitGPUCommandBuffer(commands)) {
        errors.include_failure(failure, gpu_error(errors, "Submitting the incomplete frame"));
    }
    return failure;
}
}

auto Renderer::initialize(SDL_Window& window,
                          std::filesystem::path const& executable_directory,
                          ApplicationErrors& errors) -> ApplicationResult {
    auto const path{executable_directory / "render.dxil"};
    auto const shader{read_file(path)};
    if (!shader) {
        return std::unexpected{errors.add(ApplicationError::Render,
                                          std::format("Reading {}: {}",
                                                      path_to_utf8(path),
                                                      shader.error().system_error.message()))};
    }

    constexpr auto formats{SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_DXBC};
    std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device{
        SDL_CreateGPUDevice(formats, false, "direct3d12"), SDL_DestroyGPUDevice};
    if (!device) {
        return gpu_error(errors, "Creating Direct3D 12 device");
    }

    // SDL claims the window with an SDR, VSync swapchain.
    if (!SDL_ClaimWindowForGPUDevice(device.get(), &window)) {
        return gpu_error(errors, "Claiming the game window");
    }
    device_ = device.release();

    SDL_GPUComputePipelineCreateInfo compute{};
    compute.code_size = shader->size();
    compute.code = reinterpret_cast<Uint8 const*>(shader->data());
    compute.entrypoint = "main";
    compute.format = SDL_GPU_SHADERFORMAT_DXIL;
    compute.num_readwrite_storage_textures = 1;
    compute.threadcount_x = group_size;
    compute.threadcount_y = group_size;
    compute.threadcount_z = 1;
    pipeline_ = SDL_CreateGPUComputePipeline(device_, &compute);
    if (!pipeline_) {
        return gpu_error(errors, "Creating the render.dxil compute pipeline");
    }

    SDL_GPUTextureCreateInfo texture{};
    texture.type = SDL_GPU_TEXTURETYPE_2D;
    texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texture.usage = SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture.width = window_size.width;
    texture.height = window_size.height;
    texture.layer_count_or_depth = 1;
    texture.num_levels = 1;
    output_ = SDL_CreateGPUTexture(device_, &texture);
    if (!output_) {
        return gpu_error(errors, "Creating the compute output texture");
    }

    ImGui_ImplSDLGPU3_InitInfo ui{};
    ui.Device = device_;
    ui.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(device_, &window);
    if (ui.ColorTargetFormat == SDL_GPU_TEXTUREFORMAT_INVALID) {
        return gpu_error(errors, "Querying the swapchain format");
    }

    if (!ImGui_ImplSDLGPU3_Init(&ui)) {
        return gpu_error(errors, "Initializing the ImGui renderer");
    }

    return {};
}

auto Renderer::render(SDL_Window& window, ImDrawData* draw_data, ApplicationErrors& errors)
    -> ApplicationResult {
    if (SDL_GetWindowFlags(&window) & SDL_WINDOW_MINIMIZED) {
        SDL_Delay(16);
        return {};
    }

    auto* commands{SDL_AcquireGPUCommandBuffer(device_)};
    if (!commands) {
        return gpu_error(errors, "Acquiring a command buffer");
    }

    SDL_GPUBlitInfo blit{};
    auto& target{blit.destination};
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(
            commands, &window, &target.texture, &target.w, &target.h)) {
        auto failure{gpu_error(errors, "Acquiring the swapchain texture")};
        if (!SDL_CancelGPUCommandBuffer(commands)) {
            errors.include_failure(failure, gpu_error(errors, "Cancelling the command buffer"));
        }
        return failure;
    }

    if (!target.texture) {
        if (!SDL_CancelGPUCommandBuffer(commands)) {
            return gpu_error(errors, "Cancelling an empty frame");
        }
        SDL_Delay(16);
        return {};
    }

    SDL_GPUStorageTextureReadWriteBinding binding{};
    binding.texture = output_;
    auto* compute{SDL_BeginGPUComputePass(commands, &binding, 1, nullptr, 0)};
    if (!compute) {
        return pass_error(commands, errors, "Beginning the compute pass");
    }

    SDL_BindGPUComputePipeline(compute, pipeline_);
    SDL_DispatchGPUCompute(compute,
                           (window_size.width + group_size - 1) / group_size,
                           (window_size.height + group_size - 1) / group_size,
                           1);
    SDL_EndGPUComputePass(compute);

    blit.source.texture = output_;
    blit.source.w = window_size.width;
    blit.source.h = window_size.height;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(commands, &blit);

    if (draw_data && draw_data->TotalVtxCount > 0) {
        ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, commands);

        SDL_GPUColorTargetInfo color{};
        color.texture = target.texture;
        color.load_op = SDL_GPU_LOADOP_LOAD;
        color.store_op = SDL_GPU_STOREOP_STORE;
        auto* overlay{SDL_BeginGPURenderPass(commands, &color, 1, nullptr)};
        if (!overlay) {
            return pass_error(commands, errors, "Beginning the ImGui pass");
        }

        ImGui_ImplSDLGPU3_RenderDrawData(draw_data, commands, overlay);
        SDL_EndGPURenderPass(overlay);
    }

    if (!SDL_SubmitGPUCommandBuffer(commands)) {
        return gpu_error(errors, "Submitting the frame");
    }

    return {};
}

void Renderer::shutdown(SDL_Window& window) {
    if (!device_) {
        return;
    }

    SDL_WaitForGPUIdle(device_);
    if (ImGui::GetIO().BackendRendererUserData) {
        ImGui_ImplSDLGPU3_Shutdown();
    }

    SDL_ReleaseGPUTexture(device_, output_);
    SDL_ReleaseGPUComputePipeline(device_, pipeline_);
    SDL_ReleaseWindowFromGPUDevice(device_, &window);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
}
}
