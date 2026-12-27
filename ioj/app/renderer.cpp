#include "app/renderer.h"

#include "app/application_work.h"
#include "app/frame_timings.h"
#include "app/window.h"
#include "shaders/traversal.h"
#include <ioj/files.h>
#include <ioj/levels/team.h>
#include <ioj/quaternion.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector.h>
#include <ioj/vector_value_math.h>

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
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ioj {
namespace {
auto gpu_error(ApplicationErrors& errors, std::string_view operation)
    -> std::unexpected<ErrorHandle> {
    return std::unexpected{
        errors.add(ApplicationError::Render, std::format("{}: {}", operation, SDL_GetError()))};
}

auto pass_error(SDL_GPUCommandBuffer* commands,
                ApplicationErrors& errors,
                ApplicationResult failure) -> std::unexpected<ErrorHandle> {
    // Once the swapchain texture is acquired, even a failed frame must be submitted.
    if (!SDL_SubmitGPUCommandBuffer(commands)) {
        errors.include_failure(failure, gpu_error(errors, "Submitting the incomplete frame"));
    }
    return std::unexpected{failure.error()};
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

auto team_colour(Team team) -> Vector<float, 4> {
    switch (team) {
        case Team::White:
            return {1.f, 1.f, 1.f, 0};
        case Team::Red:
            return {1.f, 0.12f, 0.08f, 0};
        case Team::Green:
            return {0.12f, 1.f, 0.25f, 0};
        case Team::Blue:
            return {0.12f, 0.45f, 1.f, 0};
        case Team::Magenta:
            return {1.f, 0.14f, 0.85f, 0};
        case Team::Yellow:
            return {1.f, 0.85f, 0.08f, 0};
    }
    std::unreachable();
}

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

    void populate(sim::LevelSim const* simulation) {
        instances.clear();
        instance_data.clear();
        if (!simulation) {
            return;
        }

        using enum sim::EntityType;
        auto const& tables{simulation->entity_tables()};
        auto const& teams{tables.teams()};
        auto const& bounds{simulation->spatial_query_manager().local_entity_bounds()};
        auto add_ships = [&](sim::EntityType type, float brightness) {
            auto const ids{tables.ids(type)};
            auto const positions{tables.locations(type)};
            auto const rotations{tables.orientations(type)};
            auto const centre{bounds.centre(type)};
            auto const size{bounds.half_extents(type) * 2.f};
            auto const count{positions.size()};
            for (std::uint32_t row{}; row < count; ++row) {
                RigidTransform3f world{rotations[row], positions[row]};
                if (type == PlayerShip) {
                    world = simulation->player_ship_simulation()->body_transform() * world;
                }

                add_cuboid(world.location + world.transform_vector(centre),
                           world.rotation,
                           size,
                           team_colour(teams[ids[row]]) * brightness);
            }
        };
        add_ships(PlayerShip, 1.4f);
        add_ships(Fighter, 0.8f);
        add_ships(CapitalShip, 0.45f);
        add_ships(Turret, 1.f);

        auto const missiles{tables.locations(Missile)};
        auto const headings{tables.orientations(Missile)};
        auto const missile_centre{bounds.centre(Missile)};
        auto const missile_size{bounds.half_extents(Missile) * Vector3f{6.f, 2.f, 2.f}};
        auto const missile_count{missiles.size()};
        for (std::uint32_t row{}; row < missile_count; ++row) {
            auto const rotation{headings[row]};
            add_cuboid(missiles[row] + rotate_vector(rotation, missile_centre),
                       rotation,
                       missile_size,
                       {1.f, 0.32f, 0.04f, 0});
        }

        auto const mines{tables.locations(Mine)};
        auto const mine_centre{bounds.centre(Mine)};
        auto const mine_size{bounds.half_extents(Mine) * 2.f};
        auto const mine_count{mines.size()};
        for (std::uint32_t row{}; row < mine_count; ++row) {
            add_cuboid(mines[row] + mine_centre, {}, mine_size, {1.f, 0.9f, 0.05f, 0});
        }

        auto const& lasers{simulation->lasers().instances()};
        auto const positions{sim::locations(lasers)};
        auto const rotations{sim::rotations(lasers)};
        auto const instigators{lasers.instigator_ids()};
        auto const laser_count{lasers.size()};
        for (std::uint32_t row{}; row < laser_count; ++row) {
            auto colour{team_colour(teams[instigators[row]])};
            colour.w() = 1.f;
            add_cuboid(positions[row], rotations[row], {240.f, 10.f, 10.f}, colour);
        }
    }

    auto upload(SDL_GPUDevice* device,
                SDL_GPUCommandBuffer* commands,
                FrameTimings& sample,
                ApplicationErrors& errors) -> ApplicationResult {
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
            auto const tlas_start{std::chrono::steady_clock::now()};
            tree.Build(instances.data(), count, static_cast<tinybvh::BVHBase**>(nullptr), 0);
            if (tree.Depth() > IOJ_TLAS_DEPTH || tree.LeafCount() != count) {
                return std::unexpected{errors.add(
                    ApplicationError::Render,
                    "TLAS exceeds traversal depth or failed to split into single-instance leaves")};
            }
            tlas.ConvertFrom(tree, false);
            sample.tlas_ms =
                FrameMilliseconds{std::chrono::steady_clock::now() - tlas_start}.count();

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

    if (!SDL_SetGPUAllowedFramesInFlight(device.get(), 1)) {
        return gpu_error(errors, "Limiting the GPU to one frame in flight");
    }

    if (!SDL_ClaimWindowForGPUDevice(device.get(), &window)) {
        return gpu_error(errors, "Claiming the game window");
    }
    device_ = device.release();

    constexpr auto present_mode{SDL_GPU_PRESENTMODE_IMMEDIATE};
    if (!SDL_WindowSupportsGPUPresentMode(device_, &window, present_mode)) {
        return std::unexpected{errors.add(
            ApplicationError::Render, "The game window does not support immediate presentation")};
    }

    if (!SDL_SetGPUSwapchainParameters(
            device_, &window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, present_mode)) {
        return gpu_error(errors, "Configuring immediate swapchain presentation");
    }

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

auto Renderer::render(SDL_Window& window,
                      sim::LevelSim const* simulation,
                      RigidTransform3f const& camera,
                      ImDrawData* draw_data,
                      FrameTimings& sample,
                      ApplicationErrors& errors) -> FrameResult {
    using Clock = std::chrono::steady_clock;
    if (SDL_GetWindowFlags(&window) & SDL_WINDOW_MINIMIZED) {
        SDL_Delay(16);
        return FrameStatus::Skipped;
    }

    auto* commands{SDL_AcquireGPUCommandBuffer(device_)};
    if (!commands) {
        return gpu_error(errors, "Acquiring a command buffer");
    }

    SDL_GPUBlitInfo blit{};
    auto& target{blit.destination};
    auto const wait_start{Clock::now()};
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(
            commands, &window, &target.texture, &target.w, &target.h)) {
        ApplicationResult failure{gpu_error(errors, "Acquiring the swapchain texture")};
        if (!SDL_CancelGPUCommandBuffer(commands)) {
            errors.include_failure(failure, gpu_error(errors, "Cancelling the command buffer"));
        }
        return std::unexpected{failure.error()};
    }

    sample.swapchain_wait_ms = FrameMilliseconds{Clock::now() - wait_start}.count();
    if (!target.texture) {
        if (!SDL_CancelGPUCommandBuffer(commands)) {
            return gpu_error(errors, "Cancelling an empty frame");
        }
        SDL_Delay(16);
        return FrameStatus::Skipped;
    }

    auto const extraction_start{Clock::now()};
    geometry_->populate(simulation);
    if (simulation) {
        sample.extraction_ms = FrameMilliseconds{Clock::now() - extraction_start}.count();
    }

    if (auto result{geometry_->upload(device_, commands, sample, errors)}; !result) {
        return pass_error(commands, errors, result);
    }

    // The shader maps the horizontal image edges to +/-1 for a 90-degree field of view.
    auto axis = [&](Vector3f local) {
        auto const world{camera.transform_vector(local)};
        return Vector<float, 4>{world.x(), world.y(), world.z(), 0.f};
    };
    Frame const frame{
        .origin = camera.location,
        .instance_count = static_cast<std::uint32_t>(geometry_->instances.size()),
        .forward = axis({1, 0, 0}),
        .right = axis({0, 1, 0}),
        .up = axis({0, 0, 1}),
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

    return FrameStatus::Submitted;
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
