#include "app/renderer.h"

#include "app/application_work.h"
#include "app/frame_timings.h"
#include "app/mesh.h"
#include "app/window.h"
#include "app/windows/system.h"
#include <ioj/files.h>
#include <ioj/levels/team.h>
#include <ioj/quaternion.h>
#include <ioj/require.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector.h>
#include <ioj/vector_value_math.h>

#include <sandbox/profiling/scope.h>
#ifdef IOJ_WITH_TRACY
#include <tracy/TracyD3D12.hpp>
#endif

#include <backends/imgui_impl_dx12.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <handleapi.h>
#include <imgui.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <synchapi.h>
#include <wrl/client.h>

#include <array>
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <format>
#include <iterator>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ioj {
namespace {
using Microsoft::WRL::ComPtr;

struct FrameTimer {
    using Clock = std::chrono::steady_clock;

    auto take_ms() -> float {
        auto const now{Clock::now()};
        return FrameMilliseconds{now - std::exchange(start, now)}.count();
    }

    Clock::time_point start{Clock::now()};
};

auto render_error(ApplicationErrors& errors, std::string_view operation, HRESULT hr)
    -> std::unexpected<ErrorHandle> {
    return std::unexpected{
        errors.add(ApplicationError::Render,
                   std::format("{} failed (HRESULT 0x{:08X})", operation, static_cast<UINT>(hr)))};
}

auto wait_for(HANDLE handle, std::string_view operation, ApplicationErrors& errors)
    -> ApplicationResult {
    if (WaitForSingleObject(handle, INFINITE) != WAIT_OBJECT_0) {
        return render_error(errors, operation, HRESULT_FROM_WIN32(GetLastError()));
    }
    return {};
}

auto select_device(IDXGIFactory6& factory, ComPtr<ID3D12Device5>& device, ApplicationErrors& errors)
    -> ApplicationResult {
    for (UINT index{};; ++index) {
        ComPtr<IDXGIAdapter1> adapter;
        auto hr{factory.EnumAdapterByGpuPreference(
            index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_IDXGIAdapter1, &adapter)};
        if (hr == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        if (FAILED(hr)) {
            return render_error(errors, "Enumerating graphics adapters", hr);
        }

        DXGI_ADAPTER_DESC1 desc{};
        hr = adapter->GetDesc1(&desc);
        if (FAILED(hr)) {
            return render_error(errors, "Reading graphics adapter information", hr);
        }
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            continue;
        }

        ComPtr<ID3D12Device5> candidate;
        hr =
            D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_ID3D12Device5, &candidate);
        if (FAILED(hr)) {
            continue;
        }

        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
        D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_5};
        if (SUCCEEDED(candidate->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS5, &options, sizeof(options))) &&
            options.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1 &&
            SUCCEEDED(candidate->CheckFeatureSupport(
                D3D12_FEATURE_SHADER_MODEL, &model, sizeof(model))) &&
            model.HighestShaderModel >= D3D_SHADER_MODEL_6_5) {
            device = std::move(candidate);
            return {};
        }
    }

    return std::unexpected{
        errors.add(ApplicationError::Render,
                   "No Direct3D 12 hardware adapter supports DXR 1.1 and Shader Model 6.5. "
                   "Update Windows and your graphics driver or use a compatible GPU.")};
}

auto ensure_buffer(ID3D12Device& device,
                   ComPtr<ID3D12Resource>& buffer,
                   UINT64 bytes,
                   D3D12_RESOURCE_STATES state,
                   ApplicationErrors& errors) -> ApplicationResult {
    {
        SANDBOX_PROFILE_SCOPE("Check buffer capacity");
        if (buffer && buffer->GetDesc().Width >= bytes) {
            return {};
        }
    }

    {
        SANDBOX_PROFILE_SCOPE("Allocate buffer");
        auto const upload{state == D3D12_RESOURCE_STATE_GENERIC_READ};
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = upload ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC const desc{
            .Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
            .Alignment = 0,
            .Width = bytes,
            .Height = 1,
            .DepthOrArraySize = 1,
            .MipLevels = 1,
            .Format = DXGI_FORMAT_UNKNOWN,
            .SampleDesc = {1, 0},
            .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
            .Flags = upload ? D3D12_RESOURCE_FLAG_NONE : D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
        };
        auto const hr{device.CreateCommittedResource(
            &heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_ID3D12Resource, &buffer)};
        if (FAILED(hr)) {
            return render_error(errors, "Creating ray tracing buffer", hr);
        }
    }
    return {};
}

auto upload(ID3D12Device& device,
            ComPtr<ID3D12Resource>& buffer,
            std::span<std::byte const> data,
            ApplicationErrors& errors) -> ApplicationResult {
    if (auto result{
            ensure_buffer(device, buffer, data.size(), D3D12_RESOURCE_STATE_GENERIC_READ, errors)};
        !result) {
        return result;
    }

    D3D12_RANGE const no_reads{};
    void* mapped{};
    {
        SANDBOX_PROFILE_SCOPE("Map upload");
        auto const hr{buffer->Map(0, &no_reads, &mapped)};
        if (FAILED(hr)) {
            return render_error(errors, "Mapping ray tracing upload", hr);
        }
    }
    {
        SANDBOX_PROFILE_SCOPE("Copy upload");
        std::memcpy(mapped, data.data(), data.size());
    }
    {
        SANDBOX_PROFILE_SCOPE("Unmap upload");
        buffer->Unmap(0, nullptr);
    }
    return {};
}

void transition(ID3D12GraphicsCommandList& commands,
                ID3D12Resource& resource,
                D3D12_RESOURCE_STATES before,
                D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER const barrier{
        .Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION,
        .Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE,
        .Transition = {&resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after},
    };
    commands.ResourceBarrier(1, &barrier);
}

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

struct GpuMesh {
    ComPtr<ID3D12Resource> blas;
    UINT normal_base{};
};

static_assert(sizeof(Vector3f) == 12);

auto mesh_geometry(D3D12_GPU_VIRTUAL_ADDRESS vertices,
                   std::size_t vertex_count,
                   D3D12_GPU_VIRTUAL_ADDRESS indices,
                   std::size_t index_count) -> D3D12_RAYTRACING_GEOMETRY_DESC {
    return {
        .Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES,
        .Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE,
        .Triangles = {
            .Transform3x4 = 0,
            .IndexFormat = DXGI_FORMAT_R32_UINT,
            .VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT,
            .IndexCount = static_cast<UINT>(index_count),
            .VertexCount = static_cast<UINT>(vertex_count),
            .IndexBuffer = indices,
            .VertexBuffer = {vertices, sizeof(Vector3f)},
        },
    };
}

struct Frame {
    Vector<float, 4> origin;
    Vector<float, 4> forward;
    Vector<float, 4> right;
    Vector<float, 4> up;
};

static_assert(sizeof(Frame) == 64);
static_assert(sizeof(Vector<float, 4>) == 16);
}

struct Renderer::State {
    static constexpr auto format{DXGI_FORMAT_R8G8B8A8_UNORM};
    static constexpr UINT frame_count{2};
    static constexpr UINT buffer_count{3};
    static constexpr UINT ui_slots{16};
    static constexpr UINT timestamp_capacity{6};

    struct FrameContext {
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList4> commands;
        ComPtr<ID3D12Resource> tlas;
        ComPtr<ID3D12Resource> scratch;
        ComPtr<ID3D12Resource> instance_buffer;
        ComPtr<ID3D12Resource> colour_buffer;
        UINT64 completion_value{};
        UINT first_query{};
        UINT timestamp_count{};
        UINT instance_count{};
        GpuFrame frame{};
    };

    ~State() {
        if (submitted) {
            // Drain even if execution succeeded but signalling the submission failed.
            auto const drain{submitted + 1};
            if (FAILED(queue->Signal(fence.Get(), drain)) ||
                FAILED(fence->SetEventOnCompletion(drain, nullptr))) {
                device->RemoveDevice();
            }
        }

#ifdef IOJ_WITH_TRACY
        if (gpu_context) {
            TracyD3D12Destroy(gpu_context);
        }
#endif

        if (ImGui::GetIO().BackendRendererUserData) {
            ImGui_ImplDX12_Shutdown();
        }

        if (frame_available) {
            CloseHandle(frame_available);
        }
        if (completion) {
            CloseHandle(completion);
        }
    }

    /* **************************************** */
    // Device and presentation

    auto create_queue(ApplicationErrors& errors) -> ApplicationResult {
        D3D12_COMMAND_QUEUE_DESC desc{};
        desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        auto hr{device->CreateCommandQueue(&desc, IID_ID3D12CommandQueue, &queue)};
        if (FAILED(hr)) {
            return render_error(errors, "Creating direct command queue", hr);
        }

#ifdef IOJ_WITH_TRACY
        gpu_context = TracyD3D12Context(device.Get(), queue.Get());
        constexpr char queue_name[]{"IOJ direct queue"};
        TracyD3D12ContextName(gpu_context, queue_name, sizeof(queue_name) - 1);
#endif

        for (UINT i{}; i < frame_count; ++i) {
            auto& slot{contexts[i]};
            slot.first_query = i * timestamp_capacity;
            hr = device->CreateCommandAllocator(
                desc.Type, IID_ID3D12CommandAllocator, &slot.allocator);
            if (FAILED(hr)) {
                return render_error(errors, "Creating command allocator", hr);
            }

            hr = device->CreateCommandList1(0,
                                            desc.Type,
                                            D3D12_COMMAND_LIST_FLAG_NONE,
                                            IID_ID3D12GraphicsCommandList4,
                                            &slot.commands);
            if (FAILED(hr)) {
                return render_error(errors, "Creating graphics command list", hr);
            }
        }

        hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_ID3D12Fence, &fence);
        if (FAILED(hr)) {
            return render_error(errors, "Creating GPU fence", hr);
        }

        completion = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!completion) {
            return render_error(
                errors, "Creating GPU completion event", HRESULT_FROM_WIN32(GetLastError()));
        }
        return {};
    }

    auto create_pipeline(std::filesystem::path const& path, ApplicationErrors& errors)
        -> ApplicationResult {
        auto const shader{read_file(path)};
        if (!shader) {
            return std::unexpected{errors.add(ApplicationError::Render,
                                              std::format("Reading {}: {}",
                                                          path_to_utf8(path),
                                                          shader.error().system_error.message()))};
        }

        auto hr{device->CreateRootSignature(
            0, shader->data(), shader->size(), IID_ID3D12RootSignature, &root)};
        if (FAILED(hr)) {
            return render_error(errors, "Loading render.dxil root signature", hr);
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root.Get();
        desc.CS = {shader->data(), shader->size()};
        hr = device->CreateComputePipelineState(&desc, IID_ID3D12PipelineState, &pipeline);
        if (FAILED(hr)) {
            return render_error(errors, "Creating render.dxil compute pipeline", hr);
        }
        return {};
    }

    auto create_swapchain(IDXGIFactory6& factory, HWND window, ApplicationErrors& errors)
        -> ApplicationResult {
        BOOL tearing{};
        auto hr{factory.CheckFeatureSupport(
            DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof(tearing))};
        if (FAILED(hr)) {
            return render_error(errors, "Checking DXGI tearing support", hr);
        }

        DXGI_SWAP_CHAIN_DESC1 desc{
            .Width = window_size.width,
            .Height = window_size.height,
            .Format = format,
            .Stereo = FALSE,
            .SampleDesc = {1, 0},
            .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
            .BufferCount = buffer_count,
            .Scaling = DXGI_SCALING_STRETCH,
            .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
            .AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED,
            .Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT,
        };
        if (tearing) {
            desc.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
            present_flags = DXGI_PRESENT_ALLOW_TEARING;
        }

        ComPtr<IDXGISwapChain1> chain;
        hr = factory.CreateSwapChainForHwnd(queue.Get(), window, &desc, nullptr, nullptr, &chain);
        if (FAILED(hr)) {
            return render_error(errors, "Creating windowed swapchain", hr);
        }

        hr = factory.MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
        if (FAILED(hr)) {
            return render_error(errors, "Disabling automatic fullscreen switching", hr);
        }

        hr = chain.As(&swapchain);
        if (FAILED(hr)) {
            return render_error(errors, "Querying IDXGISwapChain3", hr);
        }

        hr = swapchain->SetMaximumFrameLatency(frame_count);
        if (FAILED(hr)) {
            return render_error(errors, "Setting maximum frame latency", hr);
        }

        frame_available = swapchain->GetFrameLatencyWaitableObject();
        if (!frame_available) {
            return std::unexpected{
                errors.add(ApplicationError::Render, "Missing DXGI frame latency waitable object")};
        }
        return {};
    }

    auto create_targets(ApplicationErrors& errors) -> ApplicationResult {
        D3D12_DESCRIPTOR_HEAP_DESC const rtv_desc{
            .Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
            .NumDescriptors = buffer_count,
            .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE,
            .NodeMask = 0,
        };
        auto hr{device->CreateDescriptorHeap(&rtv_desc, IID_ID3D12DescriptorHeap, &rtv_heap)};
        if (FAILED(hr)) {
            return render_error(errors, "Creating render target descriptor heap", hr);
        }

        auto rtv{rtv_heap->GetCPUDescriptorHandleForHeapStart()};
        auto const stride{device->GetDescriptorHandleIncrementSize(rtv_desc.Type)};
        for (UINT i{}; i < buffer_count; ++i) {
            hr = swapchain->GetBuffer(i, IID_ID3D12Resource, &targets[i]);
            if (FAILED(hr)) {
                return render_error(errors, "Getting swapchain back buffer", hr);
            }

            device->CreateRenderTargetView(targets[i].Get(), nullptr, rtv);
            rtvs[i] = rtv;
            rtv.ptr += stride;
        }

        D3D12_DESCRIPTOR_HEAP_DESC const views{
            .Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
            .NumDescriptors = 1 + ui_slots,
            .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,
            .NodeMask = 0,
        };
        hr = device->CreateDescriptorHeap(&views, IID_ID3D12DescriptorHeap, &view_heap);
        if (FAILED(hr)) {
            return render_error(errors, "Creating shader descriptor heap", hr);
        }

        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC const texture{
            .Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            .Alignment = 0,
            .Width = window_size.width,
            .Height = window_size.height,
            .DepthOrArraySize = 1,
            .MipLevels = 1,
            .Format = format,
            .SampleDesc = {1, 0},
            .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
            .Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
        };
        hr = device->CreateCommittedResource(&heap,
                                             D3D12_HEAP_FLAG_NONE,
                                             &texture,
                                             D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                             nullptr,
                                             IID_ID3D12Resource,
                                             &output);
        if (FAILED(hr)) {
            return render_error(errors, "Creating ray tracing output texture", hr);
        }
        device->CreateUnorderedAccessView(
            output.Get(), nullptr, nullptr, view_heap->GetCPUDescriptorHandleForHeapStart());
        return {};
    }

    auto initialize_ui(ApplicationErrors& errors) -> ApplicationResult {
        ImGui_ImplDX12_InitInfo ui{};
        ui.Device = device.Get();
        ui.CommandQueue = queue.Get();
        ui.NumFramesInFlight = frame_count;
        ui.RTVFormat = format;
        ui.SrvDescriptorHeap = view_heap.Get();
        ui.UserData = this;
        ui.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* info,
                                     D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
                                     D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
            auto& slots{static_cast<State*>(info->UserData)->ui_descriptors};
            require(!slots.all(), "ImGui texture descriptors exhausted");
            UINT index{};
            while (slots.test(index)) {
                ++index;
            }
            slots.set(index);

            // Slot zero belongs to the output UAV.
            auto const stride{info->Device->GetDescriptorHandleIncrementSize(
                D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)};
            auto const offset{(index + 1) * stride};
            *cpu = info->SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
            *gpu = info->SrvDescriptorHeap->GetGPUDescriptorHandleForHeapStart();
            cpu->ptr += offset;
            gpu->ptr += offset;
        };
        ui.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* info,
                                    D3D12_CPU_DESCRIPTOR_HANDLE cpu,
                                    D3D12_GPU_DESCRIPTOR_HANDLE) {
            auto const start{info->SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart()};
            auto const stride{info->Device->GetDescriptorHandleIncrementSize(
                D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)};
            auto const index{(cpu.ptr - start.ptr) / stride - 1};
            static_cast<State*>(info->UserData)->ui_descriptors.reset(index);
        };

        if (!ImGui_ImplDX12_Init(&ui)) {
            return std::unexpected{
                errors.add(ApplicationError::Render, "Initializing the ImGui DX12 renderer")};
        }
        return {};
    }

    /* **************************************** */
    // GPU timings

    auto create_timestamps(ApplicationErrors& errors) -> ApplicationResult {
        auto hr{queue->GetTimestampFrequency(&timestamp_frequency)};
        if (FAILED(hr)) {
            return render_error(errors, "Reading direct queue timestamp frequency", hr);
        }
        if (!timestamp_frequency) {
            return std::unexpected{
                errors.add(ApplicationError::Render, "Invalid direct queue timestamp frequency")};
        }

        D3D12_QUERY_HEAP_DESC const queries{
            .Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP,
            .Count = frame_count * timestamp_capacity,
            .NodeMask = 0,
        };
        hr = device->CreateQueryHeap(&queries, IID_ID3D12QueryHeap, &timestamps);
        if (FAILED(hr)) {
            return render_error(errors, "Creating timestamp query heap", hr);
        }

        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC const buffer{
            .Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
            .Alignment = 0,
            .Width = queries.Count * sizeof(UINT64),
            .Height = 1,
            .DepthOrArraySize = 1,
            .MipLevels = 1,
            .Format = DXGI_FORMAT_UNKNOWN,
            .SampleDesc = {1, 0},
            .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
            .Flags = D3D12_RESOURCE_FLAG_NONE,
        };
        hr = device->CreateCommittedResource(&heap,
                                             D3D12_HEAP_FLAG_NONE,
                                             &buffer,
                                             D3D12_RESOURCE_STATE_COPY_DEST,
                                             nullptr,
                                             IID_ID3D12Resource,
                                             &timestamp_readback);
        if (FAILED(hr)) {
            return render_error(errors, "Creating timestamp readback buffer", hr);
        }
        return {};
    }

    void timestamp(FrameContext& slot) {
        slot.commands->EndQuery(timestamps.Get(),
                                D3D12_QUERY_TYPE_TIMESTAMP,
                                slot.first_query + slot.timestamp_count++);
    }

    // The existing submission fence protects both the query slots and their readback.
    auto collect_timestamps(FrameContext& slot, FrameTimings& sample, ApplicationErrors& errors)
        -> ApplicationResult {
        SANDBOX_PROFILE_SCOPE("Monitor GPU readback");
        if (!slot.timestamp_count) {
            return {};
        }

        auto const offset{slot.first_query * sizeof(UINT64)};
        auto const bytes{slot.timestamp_count * sizeof(UINT64)};
        D3D12_RANGE const range{offset, offset + bytes};
        void* mapped{};
        auto const hr{timestamp_readback->Map(0, &range, &mapped)};
        if (FAILED(hr)) {
            return render_error(errors, "Reading GPU timestamps", hr);
        }

        std::array<UINT64, timestamp_capacity> ticks{};
        std::memcpy(ticks.data(), static_cast<std::byte*>(mapped) + offset, bytes);
        D3D12_RANGE const no_writes{};
        timestamp_readback->Unmap(0, &no_writes);

        auto const count{std::exchange(slot.timestamp_count, 0u)};
        auto const ms = [&](UINT first, UINT last) {
            return static_cast<float>(static_cast<double>(ticks[last] - ticks[first]) * 1000.0 /
                                      static_cast<double>(timestamp_frequency));
        };
        // Only the startup list ends immediately after its acceleration structure build.
        if (count == 2) {
            blas_startup_ms = ms(0, 1);
#ifdef IOJ_WITH_TRACY
            ZoneTextF("submission=%llu blas=%.6f",
                      slot.completion_value,
                      static_cast<double>(blas_startup_ms));
#endif
            return {};
        }

        sample.blas_startup_ms = blas_startup_ms;
        auto& gpu{sample.gpu};
        gpu.submission = slot.completion_value;
        gpu.instance_count = slot.instance_count;
        gpu.total_ms = ms(0, count - 1);
        if (!slot.instance_count) {
            gpu.clear_ms = ms(0, 1);
        } else {
            gpu.tlas_ms = ms(0, 1);
            gpu.dispatch_ms = ms(1, 2);
            gpu.copy_ms = ms(2, 3);
        }

        UINT const scene_end{slot.instance_count ? 3u : 1u};
        auto const transition_start{count - 2};
        gpu.frame = slot.frame;
        if (gpu.frame == GpuFrame::WithUi) {
            gpu.imgui_ms = ms(scene_end, transition_start);
        }
        gpu.transition_ms = ms(transition_start, count - 1);
#ifdef IOJ_WITH_TRACY
        ZoneTextF("submission=%llu instances=%u total=%.6f tlas=%.6f dispatch=%.6f copy=%.6f "
                  "clear=%.6f imgui=%.6f transition=%.6f",
                  gpu.submission,
                  gpu.instance_count,
                  static_cast<double>(gpu.total_ms),
                  static_cast<double>(gpu.tlas_ms),
                  static_cast<double>(gpu.dispatch_ms),
                  static_cast<double>(gpu.copy_ms),
                  static_cast<double>(gpu.clear_ms),
                  static_cast<double>(gpu.imgui_ms),
                  static_cast<double>(gpu.transition_ms));
#endif
        return {};
    }

    /* **************************************** */
    // Command submission

    auto submit(FrameContext& slot, bool present, FrameTimings& sample, ApplicationErrors& errors)
        -> ApplicationResult {
        SANDBOX_PROFILE_SCOPE("Renderer::submit");
        FrameTimer timer;
        {
            SANDBOX_PROFILE_SCOPE("Resolve monitor queries");
            slot.commands->ResolveQueryData(timestamps.Get(),
                                            D3D12_QUERY_TYPE_TIMESTAMP,
                                            slot.first_query,
                                            slot.timestamp_count,
                                            timestamp_readback.Get(),
                                            slot.first_query * sizeof(UINT64));
        }
        {
            SANDBOX_PROFILE_SCOPE("Close command list");
            auto const hr{slot.commands->Close()};
            if (FAILED(hr)) {
                return render_error(errors, "Closing graphics command list", hr);
            }
        }
        sample.recording_ms += timer.take_ms();

        ID3D12CommandList* lists[]{slot.commands.Get()};
        {
            SANDBOX_PROFILE_SCOPE("ExecuteCommandLists");
            queue->ExecuteCommandLists(1, lists);
        }
        sample.submission = ++submitted;
        slot.completion_value = submitted;
        slot.instance_count = static_cast<UINT>(instances.size());
        sample.submission_ms = timer.take_ms();

        HRESULT presentation{S_OK};
        if (present) {
            SANDBOX_PROFILE_SCOPE("Present");
            presentation = swapchain->Present(0, present_flags);
        }
        sample.present_ms = timer.take_ms();

        HRESULT signal{};
        {
            SANDBOX_PROFILE_SCOPE("Queue Signal");
            signal = queue->Signal(fence.Get(), submitted);
        }
        sample.submission_ms += timer.take_ms();
#ifdef IOJ_WITH_TRACY
        ZoneTextF("submission=%llu present=%d", submitted, static_cast<int>(present));
#endif

        ApplicationResult result;
        if (FAILED(presentation)) {
            result = render_error(errors, "Presenting frame", presentation);
        }
        if (FAILED(signal)) {
            errors.include_failure(result, render_error(errors, "Signalling GPU fence", signal));
        }
        return result;
    }

    auto wait_gpu(FrameContext const& slot, ApplicationErrors& errors) -> ApplicationResult {
        SANDBOX_PROFILE_SCOPE("Renderer::wait_gpu");
        UINT64 initial{};
        {
            SANDBOX_PROFILE_SCOPE("GetCompletedValue initial");
            initial = fence->GetCompletedValue();
        }
        if (initial < slot.completion_value) {
            {
                SANDBOX_PROFILE_SCOPE("SetEventOnCompletion");
                auto const hr{fence->SetEventOnCompletion(slot.completion_value, completion)};
                if (FAILED(hr)) {
                    return render_error(errors, "Scheduling GPU completion event", hr);
                }
            }
            {
                SANDBOX_PROFILE_SCOPE("Fence WaitForSingleObject");
                if (auto result{wait_for(completion, "Waiting for GPU completion", errors)};
                    !result) {
                    return result;
                }
            }
        }

        UINT64 final_value{};
        {
            SANDBOX_PROFILE_SCOPE("GetCompletedValue final");
            final_value = fence->GetCompletedValue();
        }
#ifdef IOJ_WITH_TRACY
        ZoneTextF("slot=%u target=%llu initial=%llu final=%llu",
                  slot.first_query / timestamp_capacity,
                  slot.completion_value,
                  initial,
                  final_value);
#endif
        if (final_value == UINT64_MAX) {
            return render_error(
                errors, "Graphics device removed", device->GetDeviceRemovedReason());
        }
        return {};
    }

    /* **************************************** */
    // Acceleration structures

    auto prepare_build(FrameContext& slot,
                       D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS const& inputs,
                       ComPtr<ID3D12Resource>& destination,
                       ApplicationErrors& errors) -> ApplicationResult {
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sizes{};
        {
            SANDBOX_PROFILE_SCOPE("Get prebuild info");
            device->GetRaytracingAccelerationStructurePrebuildInfo(&inputs, &sizes);
            if (!sizes.ResultDataMaxSizeInBytes) {
                return std::unexpected{errors.add(
                    ApplicationError::Render, "Invalid ray tracing acceleration structure inputs")};
            }
        }

        {
            SANDBOX_PROFILE_SCOPE("Prepare destination");
            if (auto result{ensure_buffer(*device.Get(),
                                          destination,
                                          sizes.ResultDataMaxSizeInBytes,
                                          D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
                                          errors)};
                !result) {
                return result;
            }
        }
        {
            SANDBOX_PROFILE_SCOPE("Prepare scratch");
            return ensure_buffer(*device.Get(),
                                 slot.scratch,
                                 sizes.ScratchDataSizeInBytes,
                                 D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                 errors);
        }
    }

    void record_build(FrameContext& slot,
                      D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS const& inputs,
                      ID3D12Resource& destination) {
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC const desc{
            .DestAccelerationStructureData = destination.GetGPUVirtualAddress(),
            .Inputs = inputs,
            .SourceAccelerationStructureData = 0,
            .ScratchAccelerationStructureData = slot.scratch->GetGPUVirtualAddress(),
        };
        {
            SANDBOX_PROFILE_SCOPE("BuildRaytracingAccelerationStructure");
            slot.commands->BuildRaytracingAccelerationStructure(&desc, 0, nullptr);
        }
        {
            SANDBOX_PROFILE_SCOPE("Acceleration structure barrier");
            D3D12_RESOURCE_BARRIER const barrier{
                .Type = D3D12_RESOURCE_BARRIER_TYPE_UAV,
                .Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE,
                .UAV = {&destination},
            };
            slot.commands->ResourceBarrier(1, &barrier);
        }
    }

    auto build_geometry(ApplicationErrors& errors) -> ApplicationResult {
        SANDBOX_PROFILE_SCOPE("Startup geometry");
        static constexpr auto fighter_path{
            R"(C:\dev\ioj\xmas_unpack\ioj\meshes\fighter\capital_ship_fighter.glb)"};
        auto const model{load_mesh(fighter_path, errors)};
        if (!model) {
            return std::unexpected{model.error()};
        }

        MeshGeometry packed{
            .positions = {
                {-0.5f, -0.5f, -0.5f},
                {0.5f, -0.5f, -0.5f},
                {0.5f, 0.5f, -0.5f},
                {-0.5f, 0.5f, -0.5f},
                {-0.5f, -0.5f, 0.5f},
                {0.5f, -0.5f, 0.5f},
                {0.5f, 0.5f, 0.5f},
                {-0.5f, 0.5f, 0.5f},
            },
            .indices = {
                0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
                3, 7, 6, 3, 6, 2, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5,
            },
            .triangle_normals = {},
        };
        if (!compute_triangle_normals(packed) || packed.triangle_normals.size() > 0xffffffu) {
            return std::unexpected{
                errors.add(ApplicationError::Render, "Invalid cube geometry or normal base")};
        }

        fighter.normal_base = static_cast<UINT>(packed.triangle_normals.size());
        auto const cube_vertices{packed.positions.size()};
        auto const cube_indices{packed.indices.size()};
        packed.positions.append_range(model->positions);
        packed.indices.append_range(model->indices);
        packed.triangle_normals.append_range(model->triangle_normals);

        // The startup fence releases the first context's uploads for frame use.
        auto& slot{contexts.front()};
        if (auto result{upload(*device.Get(),
                               slot.instance_buffer,
                               std::as_bytes(std::span{packed.positions}),
                               errors)};
            !result) {
            return result;
        }
        if (auto result{upload(*device.Get(),
                               slot.colour_buffer,
                               std::as_bytes(std::span{packed.indices}),
                               errors)};
            !result) {
            return result;
        }
        if (auto result{upload(
                *device.Get(), normals, std::as_bytes(std::span{packed.triangle_normals}), errors)};
            !result) {
            return result;
        }

        auto const vertices{slot.instance_buffer->GetGPUVirtualAddress()};
        auto const indices{slot.colour_buffer->GetGPUVirtualAddress()};
        auto const cube_geometry{mesh_geometry(vertices, cube_vertices, indices, cube_indices)};
        auto const fighter_geometry{mesh_geometry(vertices + cube_vertices * sizeof(Vector3f),
                                                  model->positions.size(),
                                                  indices + cube_indices * sizeof(std::uint32_t),
                                                  model->indices.size())};
        auto const inputs = [](D3D12_RAYTRACING_GEOMETRY_DESC const& geometry) {
            return D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS{
                .Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL,
                .Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE,
                .NumDescs = 1,
                .DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY,
                .pGeometryDescs = &geometry,
            };
        };
        auto const cube_inputs{inputs(cube_geometry)};
        auto const fighter_inputs{inputs(fighter_geometry)};

        // Both builds must reference the final scratch allocation.
        if (auto result{prepare_build(slot, cube_inputs, cube.blas, errors)}; !result) {
            return result;
        }
        if (auto result{prepare_build(slot, fighter_inputs, fighter.blas, errors)}; !result) {
            return result;
        }
        if (auto result{begin_frame(slot, errors)}; !result) {
            return result;
        }
        {
            SANDBOX_PROFILE_SCOPE("Record startup BLAS builds");
#ifdef IOJ_WITH_TRACY
            TracyD3D12Zone(gpu_context, slot.commands.Get(), "Startup BLAS builds");
#endif
            timestamp(slot);
            record_build(slot, cube_inputs, *cube.blas.Get());
            D3D12_RESOURCE_BARRIER const scratch_barrier{
                .Type = D3D12_RESOURCE_BARRIER_TYPE_UAV,
                .Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE,
                .UAV = {slot.scratch.Get()},
            };
            slot.commands->ResourceBarrier(1, &scratch_barrier);
            record_build(slot, fighter_inputs, *fighter.blas.Get());
            timestamp(slot);
        }

        FrameTimings startup{};
        if (auto result{submit(slot, false, startup, errors)}; !result) {
            return result;
        }
        if (auto result{wait_gpu(slot, errors)}; !result) {
            return result;
        }
        return collect_timestamps(slot, startup, errors);
    }

    void populate(sim::LevelSim const* simulation) {
        instances.clear();
        colours.clear();
        if (!simulation) {
            return;
        }

        auto const cube_address{cube.blas->GetGPUVirtualAddress()};
        auto add_instance = [&](D3D12_GPU_VIRTUAL_ADDRESS address,
                                UINT normal_base,
                                Vector3f centre,
                                Quaternion4f orientation,
                                Vector3f size,
                                Vector<float, 4> colour) {
            auto const x{rotate_vector(orientation, {size.x(), 0.f, 0.f})};
            auto const y{rotate_vector(orientation, {0.f, size.y(), 0.f})};
            auto const z{rotate_vector(orientation, {0.f, 0.f, size.z()})};
            auto& instance{instances.emplace_back()};
            for (int row{}; row < 3; ++row) {
                instance.Transform[row][0] = x[row];
                instance.Transform[row][1] = y[row];
                instance.Transform[row][2] = z[row];
                instance.Transform[row][3] = centre[row];
            }
            instance.InstanceID = normal_base;
            instance.InstanceMask = 0xff;
            instance.AccelerationStructure = address;
            colours.push_back(colour);
        };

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

                add_instance(cube_address,
                             cube.normal_base,
                             world.location + world.transform_vector(centre),
                             world.rotation,
                             size,
                             team_colour(teams[ids[row]]) * brightness);
            }
        };
        {
            SANDBOX_PROFILE_SCOPE("Extract Player ship");
            add_ships(PlayerShip, 1.4f);
        }
        {
            SANDBOX_PROFILE_SCOPE("Extract Fighters");
            auto const address{fighter.blas->GetGPUVirtualAddress()};
            auto const ids{tables.ids(Fighter)};
            auto const positions{tables.locations(Fighter)};
            auto const rotations{tables.orientations(Fighter)};
            auto const count{positions.size()};
            for (std::uint32_t row{}; row < count; ++row) {
                add_instance(address,
                             fighter.normal_base,
                             positions[row],
                             rotations[row],
                             {1.f, 1.f, 1.f},
                             team_colour(teams[ids[row]]) * 0.8f);
            }
        }
        {
            SANDBOX_PROFILE_SCOPE("Extract Capital ships");
            add_ships(CapitalShip, 0.45f);
        }
        {
            SANDBOX_PROFILE_SCOPE("Extract Turrets");
            add_ships(Turret, 1.f);
        }

        {
            SANDBOX_PROFILE_SCOPE("Extract Missiles");
            auto const missiles{tables.locations(Missile)};
            auto const headings{tables.orientations(Missile)};
            auto const missile_centre{bounds.centre(Missile)};
            auto const missile_size{bounds.half_extents(Missile) * Vector3f{6.f, 2.f, 2.f}};
            auto const missile_count{missiles.size()};
            for (std::uint32_t row{}; row < missile_count; ++row) {
                auto const rotation{headings[row]};
                add_instance(cube_address,
                             cube.normal_base,
                             missiles[row] + rotate_vector(rotation, missile_centre),
                             rotation,
                             missile_size,
                             {1.f, 0.32f, 0.04f, 0});
            }
        }

        {
            SANDBOX_PROFILE_SCOPE("Extract Mines");
            auto const mines{tables.locations(Mine)};
            auto const mine_centre{bounds.centre(Mine)};
            auto const mine_size{bounds.half_extents(Mine) * 2.f};
            auto const mine_count{mines.size()};
            for (std::uint32_t row{}; row < mine_count; ++row) {
                add_instance(cube_address,
                             cube.normal_base,
                             mines[row] + mine_centre,
                             {},
                             mine_size,
                             {1.f, 0.9f, 0.05f, 0});
            }
        }

        {
            SANDBOX_PROFILE_SCOPE("Extract Lasers");
            auto const& lasers{simulation->lasers().instances()};
            auto const positions{sim::locations(lasers)};
            auto const rotations{sim::rotations(lasers)};
            auto const instigators{lasers.instigator_ids()};
            auto const laser_count{lasers.size()};
            for (std::uint32_t row{}; row < laser_count; ++row) {
                auto colour{team_colour(teams[instigators[row]])};
                colour.w() = 1.f;
                add_instance(cube_address,
                             cube.normal_base,
                             positions[row],
                             rotations[row],
                             {240.f, 10.f, 10.f},
                             colour);
            }
        }
    }

    auto build_tlas(FrameContext& slot,
                    FrameTimer& timer,
                    FrameTimings& sample,
                    ApplicationErrors& errors) -> ApplicationResult {
        if (instances.size() >
            D3D12_RAYTRACING_MAX_INSTANCES_PER_TOP_LEVEL_ACCELERATION_STRUCTURE) {
            return std::unexpected{
                errors.add(ApplicationError::Render, "Scene exceeds the DXR instance limit")};
        }

        {
            SANDBOX_PROFILE_SCOPE("Upload instances");
            if (auto result{upload(*device.Get(),
                                   slot.instance_buffer,
                                   std::as_bytes(std::span{instances}),
                                   errors)};
                !result) {
                return result;
            }
        }
        {
            SANDBOX_PROFILE_SCOPE("Upload colours");
            if (auto result{upload(
                    *device.Get(), slot.colour_buffer, std::as_bytes(std::span{colours}), errors)};
                !result) {
                return result;
            }
        }
        sample.upload_ms = timer.take_ms();

        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS const inputs{
            .Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL,
            .Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE,
            .NumDescs = static_cast<UINT>(instances.size()),
            .DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY,
            .InstanceDescs = slot.instance_buffer->GetGPUVirtualAddress(),
        };
        {
            SANDBOX_PROFILE_SCOPE("Prepare TLAS");
            if (auto result{prepare_build(slot, inputs, slot.tlas, errors)}; !result) {
                return result;
            }
        }
        sample.tlas_prep_ms = timer.take_ms();

        {
            SANDBOX_PROFILE_SCOPE("Record TLAS");
#ifdef IOJ_WITH_TRACY
            TracyD3D12Zone(gpu_context, slot.commands.Get(), "TLAS");
#endif
            timestamp(slot);
            record_build(slot, inputs, *slot.tlas.Get());
            timestamp(slot);
        }
        return {};
    }

    /* **************************************** */
    // Frame recording

    auto begin_frame(FrameContext& slot, ApplicationErrors& errors) -> ApplicationResult {
        {
            SANDBOX_PROFILE_SCOPE("Reset allocator");
            auto const hr{slot.allocator->Reset()};
            if (FAILED(hr)) {
                return render_error(errors, "Resetting command allocator", hr);
            }
        }

        {
            SANDBOX_PROFILE_SCOPE("Reset command list");
            auto const hr{slot.commands->Reset(slot.allocator.Get(), pipeline.Get())};
            if (FAILED(hr)) {
                return render_error(errors, "Resetting graphics command list", hr);
            }
        }
        {
            SANDBOX_PROFILE_SCOPE("Set descriptor heaps");
            ID3D12DescriptorHeap* heaps[]{view_heap.Get()};
            slot.commands->SetDescriptorHeaps(1, heaps);
        }
        return {};
    }

    void trace(FrameContext& slot, RigidTransform3f const& camera, ID3D12Resource& target) {
        auto padded = [](Vector3f vector) {
            return Vector<float, 4>{vector.x(), vector.y(), vector.z(), 0.f};
        };
        Frame const frame{
            .origin = padded(camera.location),
            .forward = padded(camera.transform_vector({1, 0, 0})),
            .right = padded(camera.transform_vector({0, 1, 0})),
            .up = padded(camera.transform_vector({0, 0, 1})),
        };
        auto& commands{slot.commands};
        {
            SANDBOX_PROFILE_SCOPE("Set compute roots");
            commands->SetComputeRootSignature(root.Get());
            commands->SetComputeRoot32BitConstants(0, 16, &frame, 0);
            commands->SetComputeRootShaderResourceView(1, slot.tlas->GetGPUVirtualAddress());
            commands->SetComputeRootShaderResourceView(2,
                                                       slot.colour_buffer->GetGPUVirtualAddress());
            commands->SetComputeRootShaderResourceView(3, normals->GetGPUVirtualAddress());
            commands->SetComputeRootDescriptorTable(
                4, view_heap->GetGPUDescriptorHandleForHeapStart());
        }

        {
            SANDBOX_PROFILE_SCOPE("Record Dispatch");
#ifdef IOJ_WITH_TRACY
            TracyD3D12Zone(gpu_context, slot.commands.Get(), "Dispatch");
#endif
            constexpr UINT group_size{8};
            commands->Dispatch((window_size.width + group_size - 1) / group_size,
                               (window_size.height + group_size - 1) / group_size,
                               1);
        }
        timestamp(slot);

        {
            SANDBOX_PROFILE_SCOPE("Record Copy and transitions");
#ifdef IOJ_WITH_TRACY
            TracyD3D12Zone(gpu_context, slot.commands.Get(), "Copy and transitions");
#endif
            {
                SANDBOX_PROFILE_SCOPE("Copy source and destination barriers");
                transition(*commands.Get(),
                           *output.Get(),
                           D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                           D3D12_RESOURCE_STATE_COPY_SOURCE);
                transition(*commands.Get(),
                           target,
                           D3D12_RESOURCE_STATE_PRESENT,
                           D3D12_RESOURCE_STATE_COPY_DEST);
            }
            {
                SANDBOX_PROFILE_SCOPE("CopyResource");
                commands->CopyResource(&target, output.Get());
            }
            {
                SANDBOX_PROFILE_SCOPE("Restore output and target barriers");
                transition(*commands.Get(),
                           *output.Get(),
                           D3D12_RESOURCE_STATE_COPY_SOURCE,
                           D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                transition(*commands.Get(),
                           target,
                           D3D12_RESOURCE_STATE_COPY_DEST,
                           D3D12_RESOURCE_STATE_RENDER_TARGET);
            }
        }
        timestamp(slot);
    }

    ComPtr<ID3D12Device5> device;
    ComPtr<ID3D12CommandQueue> queue;
#ifdef IOJ_WITH_TRACY
    TracyD3D12Ctx gpu_context{};
#endif
    std::array<FrameContext, frame_count> contexts;
    ComPtr<ID3D12Fence> fence;
    UINT64 submitted{};
    HANDLE completion{};

    ComPtr<ID3D12QueryHeap> timestamps;
    ComPtr<ID3D12Resource> timestamp_readback;
    UINT64 timestamp_frequency{};
    float blas_startup_ms{};

    ComPtr<IDXGISwapChain3> swapchain;
    UINT present_flags{};
    HANDLE frame_available{};
    ComPtr<ID3D12DescriptorHeap> rtv_heap;
    std::array<ComPtr<ID3D12Resource>, buffer_count> targets;
    std::array<D3D12_CPU_DESCRIPTOR_HANDLE, buffer_count> rtvs{};

    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12DescriptorHeap> view_heap;
    std::bitset<ui_slots> ui_descriptors;
    ComPtr<ID3D12Resource> output;

    GpuMesh cube;
    GpuMesh fighter;
    ComPtr<ID3D12Resource> normals;
    std::vector<D3D12_RAYTRACING_INSTANCE_DESC> instances;
    std::vector<Vector<float, 4>> colours;
};

Renderer::Renderer() = default;
Renderer::~Renderer() = default;

auto Renderer::initialize(SDL_Window& window,
                          std::filesystem::path const& executable_directory,
                          ApplicationErrors& errors) -> ApplicationResult {
    auto const properties{SDL_GetWindowProperties(&window)};
    auto const hwnd{static_cast<HWND>(
        SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))};
    if (!hwnd) {
        return std::unexpected{
            errors.add(ApplicationError::Render,
                       std::format("Getting SDL window handle: {}", SDL_GetError()))};
    }

    ComPtr<IDXGIFactory6> factory;
    auto const hr{CreateDXGIFactory2(0, IID_IDXGIFactory6, &factory)};
    if (FAILED(hr)) {
        return render_error(errors, "Creating DXGI factory", hr);
    }

    auto state{std::make_unique<State>()};
    if (auto result{select_device(*factory.Get(), state->device, errors)}; !result) {
        return result;
    }
    if (auto result{state->create_queue(errors)}; !result) {
        return result;
    }
    if (auto result{state->create_timestamps(errors)}; !result) {
        return result;
    }
    if (auto result{state->create_pipeline(executable_directory / "render.dxil", errors)};
        !result) {
        return result;
    }
    if (auto result{state->create_swapchain(*factory.Get(), hwnd, errors)}; !result) {
        return result;
    }
    if (auto result{state->create_targets(errors)}; !result) {
        return result;
    }
    if (auto result{state->build_geometry(errors)}; !result) {
        return result;
    }
    if (auto result{state->initialize_ui(errors)}; !result) {
        return result;
    }

    state_ = std::move(state);
    return {};
}

auto Renderer::render(SDL_Window& window,
                      sim::LevelSim const* simulation,
                      RigidTransform3f const& camera,
                      ImDrawData* draw_data,
                      FrameTimings& sample,
                      ApplicationErrors& errors) -> FrameResult {
    SANDBOX_PROFILE_SCOPE("Renderer::render");
    if (SDL_GetWindowFlags(&window) & SDL_WINDOW_MINIMIZED) {
        SDL_Delay(16);
        return FrameStatus::Skipped;
    }

    auto& state{*state_};
    // Submission one built both meshes synchronously in the first context.
    auto const slot_index{(state.submitted - 1) % State::frame_count};
    auto& slot{state.contexts[slot_index]};
#ifdef IOJ_WITH_TRACY
    ZoneTextF("slot=%llu target=%llu", slot_index, slot.completion_value);
#endif
    FrameTimer timer;
    if (auto result{state.wait_gpu(slot, errors)}; !result) {
        return std::unexpected{result.error()};
    }
    sample.fence_wait_ms = timer.take_ms();

    {
        SANDBOX_PROFILE_SCOPE("DXGI frame availability");
        if (auto result{
                wait_for(state.frame_available, "Waiting for swapchain availability", errors)};
            !result) {
            return std::unexpected{result.error()};
        }
    }
    sample.dxgi_wait_ms = timer.take_ms();

    if (auto result{state.collect_timestamps(slot, sample, errors)}; !result) {
        return std::unexpected{result.error()};
    }

#ifdef IOJ_WITH_TRACY
    {
        SANDBOX_PROFILE_SCOPE("Tracy GPU collection");
        TracyD3D12Collect(state.gpu_context);
    }
#endif

    timer = {};
    {
        SANDBOX_PROFILE_SCOPE("Extract scene");
        state.populate(simulation);
#ifdef IOJ_WITH_TRACY
        ZoneTextF("instances=%zu", state.instances.size());
#endif
    }
    sample.extraction_ms = timer.take_ms();

    if (auto result{state.begin_frame(slot, errors)}; !result) {
        return std::unexpected{result.error()};
    }

    auto const index{state.swapchain->GetCurrentBackBufferIndex()};
    auto& target{*state.targets[index].Get()};
    auto const rtv{state.rtvs[index]};
    auto& commands{*slot.commands.Get()};
    if (state.instances.empty()) {
        constexpr float background[]{0.006f, 0.009f, 0.02f, 1.f};
        state.timestamp(slot);
        {
            SANDBOX_PROFILE_SCOPE("Record Clear");
#ifdef IOJ_WITH_TRACY
            TracyD3D12Zone(state.gpu_context, slot.commands.Get(), "Clear");
#endif
            transition(
                commands, target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
            commands.ClearRenderTargetView(rtv, background, 0, nullptr);
        }
        state.timestamp(slot);
    } else {
        sample.recording_ms = timer.take_ms();
        if (auto result{state.build_tlas(slot, timer, sample, errors)}; !result) {
            return std::unexpected{result.error()};
        }
        state.trace(slot, camera, target);
    }

    slot.frame = GpuFrame::WithoutUi;
    if (draw_data && draw_data->TotalVtxCount > 0) {
        slot.frame = GpuFrame::WithUi;
        {
            SANDBOX_PROFILE_SCOPE("Record ImGui");
#ifdef IOJ_WITH_TRACY
            TracyD3D12Zone(state.gpu_context, slot.commands.Get(), "ImGui");
#endif
            commands.OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            ImGui_ImplDX12_RenderDrawData(draw_data, &commands);
        }
        state.timestamp(slot);
    }

    {
        SANDBOX_PROFILE_SCOPE("Record Final transition");
#ifdef IOJ_WITH_TRACY
        TracyD3D12Zone(state.gpu_context, slot.commands.Get(), "Final transition");
#endif
        transition(
            commands, target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    }
    state.timestamp(slot);
    sample.recording_ms += timer.take_ms();

    if (auto result{state.submit(slot, true, sample, errors)}; !result) {
        return std::unexpected{result.error()};
    }
    return FrameStatus::Submitted;
}

void Renderer::shutdown() {
    state_.reset();
}
}
