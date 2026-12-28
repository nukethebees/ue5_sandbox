#pragma once

#include <chrono>
#include <cstdint>
#include <ratio>

namespace ioj {
using FrameMilliseconds = std::chrono::duration<float, std::milli>;

enum class GpuFrame { Unavailable, WithoutUi, WithUi };

struct GpuTimings {
    std::uint64_t submission{};
    GpuFrame frame{};
    std::uint32_t instance_count{};
    float total_ms{};
    float tlas_ms{};
    float dispatch_ms{};
    float copy_ms{};
    float clear_ms{};
    float imgui_ms{};
    float transition_ms{};
};

struct FrameTimings {
    std::uint64_t submission{};
    std::uint64_t completed_ticks{};
    float ticks_per_second{};
    float frame_ms{};
    float simulation_ms{};
    float frame_prep_ms{};
    float fence_wait_ms{};
    float dxgi_wait_ms{};
    float extraction_ms{};
    float upload_ms{};
    float tlas_prep_ms{};
    float recording_ms{};
    float submission_ms{};
    float present_ms{};
    float blas_startup_ms{};
    GpuTimings gpu{};
};

struct FrameTimingWindow {
    FrameTimings total{};
    std::uint32_t submissions{};
    std::uint32_t gpu_frames{};
};
}
