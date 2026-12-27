#include "app/renderer.h"

#include "app/application_work.h"
#include "app/window.h"
#include "shaders/traversal.h"
#include <ioj/files.h>
#include <ioj/quaternion.h>
#include <ioj/vector.h>

#include <backends/imgui_impl_sdlgpu3.h>
#include <imgui.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <tiny_bvh.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace ioj {
namespace {
auto gpu_error(ApplicationErrors& errors, std::string_view operation) -> ApplicationResult {
    return std::unexpected{
        errors.add(ApplicationError::Render, std::format("{}: {}", operation, SDL_GetError()))};
}

auto pass_error(SDL_GPUCommandBuffer* commands,
                ApplicationErrors& errors,
                ApplicationResult failure) -> ApplicationResult {
    // Once the swapchain texture is acquired, even a failed frame must be submitted.
    if (!SDL_SubmitGPUCommandBuffer(commands)) {
        errors.include_failure(failure, gpu_error(errors, "Submitting the incomplete frame"));
    }
    return failure;
}

struct UploadBuffer {
    void release(SDL_GPUDevice* device) {
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUBuffer(device, storage);
        *this = {};
    }

    auto upload(SDL_GPUDevice* device,
                SDL_GPUCopyPass* copy,
                std::span<std::byte const> data,
                ApplicationErrors& errors) -> ApplicationResult {
        // Even an empty frame needs valid descriptors for the compute pipeline.
        auto const size{static_cast<Uint32>(data.size())};
        if (!storage || size > capacity) {
            release(device);
            capacity = size == 0 ? 4u : std::bit_ceil(size);
            SDL_GPUBufferCreateInfo const buffer_info{
                SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, capacity, 0};
            storage = SDL_CreateGPUBuffer(device, &buffer_info);
            if (!storage) {
                return gpu_error(errors, "Creating ray tracing storage");
            }

            SDL_GPUTransferBufferCreateInfo const transfer_info{
                SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, capacity, 0};
            transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
            if (!transfer) {
                return gpu_error(errors, "Creating ray tracing transfer buffer");
            }
        }

        if (data.empty()) {
            return {};
        }

        auto* mapped{SDL_MapGPUTransferBuffer(device, transfer, true)};
        if (!mapped) {
            return gpu_error(errors, "Mapping ray tracing transfer buffer");
        }
        std::memcpy(mapped, data.data(), size);
        SDL_UnmapGPUTransferBuffer(device, transfer);

        SDL_GPUTransferBufferLocation const source{transfer, 0};
        SDL_GPUBufferRegion const destination{storage, 0, size};
        SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        return {};
    }

    SDL_GPUBuffer* storage{};
    SDL_GPUTransferBuffer* transfer{};
    Uint32 capacity{};
};

struct InstanceData {
    std::array<Vector<float, 4>, 3> inverse;
    Vector<float, 4> colour;
};

struct Frame {
    Vector3f origin;
    std::uint32_t instance_count;
    Vector<float, 4> forward;
    Vector<float, 4> right;
    Vector<float, 4> up;
};

static_assert(sizeof(Frame) == 64 && offsetof(Frame, instance_count) == 12);
static_assert(offsetof(Frame, forward) == 16 && offsetof(Frame, right) == 32 &&
              offsetof(Frame, up) == 48);

using Node = tinybvh::BVH_GPU::BVHNode;
static_assert(sizeof(Node) == 64);
static_assert(offsetof(Node, lmin) == 0 && offsetof(Node, left) == 12);
static_assert(offsetof(Node, lmax) == 16 && offsetof(Node, right) == 28);
static_assert(offsetof(Node, rmin) == 32 && offsetof(Node, rmax) == 48);
static_assert(sizeof(tinybvh::bvhvec4) == 16 && sizeof(std::uint32_t) == 4);
static_assert(sizeof(InstanceData) == 64 && offsetof(InstanceData, colour) == 48);
static_assert(sizeof(Vector<float, 4>) == 16 && offsetof(InstanceData, inverse) == 0);
}

struct Renderer::Geometry {
    static constexpr unsigned binding_count{5};
    static_assert(IOJ_TLAS_DEPTH * 2 <= TINYBVH_STACK_SIZE);

    void build_cube() {
        static constexpr tinybvh::bvhvec4 vertices[]{
            {-0.5f, -0.5f, -0.5f, 1.f},
            {0.5f, -0.5f, -0.5f, 1.f},
            {0.5f, 0.5f, -0.5f, 1.f},
            {-0.5f, 0.5f, -0.5f, 1.f},
            {-0.5f, -0.5f, 0.5f, 1.f},
            {0.5f, -0.5f, 0.5f, 1.f},
            {0.5f, 0.5f, 0.5f, 1.f},
            {-0.5f, 0.5f, 0.5f, 1.f},
        };
        static constexpr std::uint32_t indices[]{
            0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
            3, 7, 6, 3, 6, 2, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5,
        };
        cube.Build(tinybvh::bvhvec4slice{vertices, 8}, indices, 12);
    }

    void add_cuboid(Vector3f centre,
                    Quaternion4f orientation,
                    Vector3f size,
                    Vector<float, 4> colour) {
        auto& instance{instances.emplace_back(0u)};
        auto const x{rotate_vector(orientation, {size.x(), 0.f, 0.f})};
        auto const y{rotate_vector(orientation, {0.f, size.y(), 0.f})};
        auto const z{rotate_vector(orientation, {0.f, 0.f, size.z()})};
        auto& transform{instance.transform};
        for (int row{}; row < 3; ++row) {
            transform[4 * row] = x[row];
            transform[4 * row + 1] = y[row];
            transform[4 * row + 2] = z[row];
            transform[4 * row + 3] = centre[row];
        }
        instance.Update(&cube);

        auto& data{instance_data.emplace_back()};
        std::memcpy(data.inverse.data(), instance.invTransform.cell, sizeof(data.inverse));
        data.colour = colour;
    }

    void populate() {
        instances.clear();
        instance_data.clear();
        add_cuboid({850, -400, 0},
                   normalized(Quaternion4f{0, 0, 0.25f, 1}),
                   {260, 220, 340},
                   {0.12f, 0.6f, 1.f, 0});
        add_cuboid({1050, 0, 100},
                   normalized(Quaternion4f{0.2f, -0.3f, 0, 1}),
                   {300, 370, 170},
                   {1.f, 0.32f, 0.08f, 0});
        add_cuboid({750, 360, -40},
                   normalized(Quaternion4f{-0.3f, 0, -0.2f, 1}),
                   {190, 150, 270},
                   {0.18f, 0.9f, 0.4f, 0});
        add_cuboid({700, 0, -180},
                   normalized(Quaternion4f{0, 0, 0.7f, 1}),
                   {240, 10, 10},
                   {1.f, 0.15f, 0.04f, 1});
    }

    auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, ApplicationErrors& errors)
        -> ApplicationResult {
        std::array<std::span<std::byte const>, binding_count> data{};
        if (!instances.empty()) {
            if (instances.size() > (1u << 24)) {
                return std::unexpected{errors.add(ApplicationError::Render,
                                                  "TLAS exceeds TinyBVH's 24-bit leaf offsets")};
            }

            // Instances already have world bounds. Check the binary tree before TinyBVH
            // packs its leaves and uses two conversion stack slots per level.
            auto& tree{tlas.bvh};
            tree.settings.keepSplitting = true;
            auto const count{static_cast<std::uint32_t>(instances.size())};
            tree.Build(instances.data(), count, static_cast<tinybvh::BVHBase**>(nullptr), 0);
            if (tree.Depth() > IOJ_TLAS_DEPTH || tree.LeafCount() != count) {
                return std::unexpected{errors.add(
                    ApplicationError::Render,
                    "TLAS exceeds traversal depth or failed to split into single-instance leaves")};
            }
            tlas.ConvertFrom(tree, false);
            data[0] = std::as_bytes(std::span{tlas.bvhNode, tlas.usedNodes});
            data[1] = std::as_bytes(std::span{tree.primIdx, tree.idxCount});
            data[2] = std::as_bytes(std::span{instance_data});
        }

        if (!buffers[3].storage) {
            data[3] = std::as_bytes(std::span{cube.bvhNode, cube.usedNodes});
            auto const& vertices{cube.orderedVerts};
            data[4] = std::as_bytes(std::span{vertices.data, vertices.count * vertices.stride});
        }

        auto* copy{SDL_BeginGPUCopyPass(commands)};
        if (!copy) {
            return gpu_error(errors, "Beginning ray tracing uploads");
        }

        for (unsigned i{}; i < binding_count; ++i) {
            auto result{buffers[i].upload(device, copy, data[i], errors)};
            if (!result) {
                SDL_EndGPUCopyPass(copy);
                return result;
            }
        }
        SDL_EndGPUCopyPass(copy);
        return {};
    }

    tinybvh::BVH_GPU cube;
    std::vector<tinybvh::BLASInstance> instances;
    std::vector<InstanceData> instance_data;
    tinybvh::BVH_GPU tlas;
    std::array<UploadBuffer, binding_count> buffers;
};

Renderer::Renderer() = default;
Renderer::~Renderer() = default;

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

    geometry_ = std::make_unique<Geometry>();
    geometry_->build_cube();
    auto const& cube{geometry_->cube};
    if (cube.bvh.Depth() > IOJ_CUBE_DEPTH || cube.orderedVerts.count != 36 ||
        cube.orderedVerts.stride != sizeof(tinybvh::bvhvec4)) {
        return std::unexpected{
            errors.add(ApplicationError::Render, "Unsupported cube BLAS layout")};
    }

    SDL_GPUComputePipelineCreateInfo compute{};
    compute.code_size = shader->size();
    compute.code = reinterpret_cast<Uint8 const*>(shader->data());
    compute.entrypoint = "main";
    compute.format = SDL_GPU_SHADERFORMAT_DXIL;
    compute.num_readonly_storage_buffers = Geometry::binding_count;
    compute.num_readwrite_storage_textures = 1;
    compute.num_uniform_buffers = 1;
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

    geometry_->populate();
    if (auto result{geometry_->upload(device_, commands, errors)}; !result) {
        return pass_error(commands, errors, result);
    }

    Frame const frame{
        .origin = {},
        .instance_count = static_cast<std::uint32_t>(geometry_->instances.size()),
        .forward = {1, 0, 0, 0},
        .right = {0, 1, 0, 0},
        .up = {0, 0, 1, 0},
    };
    SDL_PushGPUComputeUniformData(commands, 0, &frame, sizeof(frame));

    SDL_GPUStorageTextureReadWriteBinding binding{};
    binding.texture = output_;
    auto* compute{SDL_BeginGPUComputePass(commands, &binding, 1, nullptr, 0)};
    if (!compute) {
        return pass_error(commands, errors, gpu_error(errors, "Beginning the compute pass"));
    }

    SDL_BindGPUComputePipeline(compute, pipeline_);
    std::array<SDL_GPUBuffer*, Geometry::binding_count> storage{};
    for (unsigned i{}; i < Geometry::binding_count; ++i) {
        storage[i] = geometry_->buffers[i].storage;
    }
    SDL_BindGPUComputeStorageBuffers(compute, 0, storage.data(), Geometry::binding_count);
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
            return pass_error(commands, errors, gpu_error(errors, "Beginning the ImGui pass"));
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

    if (geometry_) {
        for (auto& buffer : geometry_->buffers) {
            buffer.release(device_);
        }
        geometry_.reset();
    }

    SDL_ReleaseGPUTexture(device_, output_);
    SDL_ReleaseGPUComputePipeline(device_, pipeline_);
    SDL_ReleaseWindowFromGPUDevice(device_, &window);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
}
}
