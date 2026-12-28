#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <ratio>

namespace ioj {
using FrameMilliseconds = std::chrono::duration<float, std::milli>;

enum class GpuFrame { Unavailable, WithoutUi, WithUi };

struct GpuTimings {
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

struct FrameCapture {
    std::uint64_t simulation_tick{};
    std::uint64_t waited_tick{};
    std::uint32_t submitted_instances{};
    GpuFrame submitted_frame{};
    std::uint32_t camera_moved{};
    float monitor_frame_ms{};
    float monitor_gpu_ms{};
    std::uint64_t cpu_frequency{};
    std::uint64_t gpu_frequency{};
    std::uint64_t submitted{};
    std::uint64_t waited{};
    std::uint64_t completed_at_entry{};
    std::uint64_t wait_start{};
    std::uint64_t registration_start{};
    std::uint64_t block_start{};
    std::uint64_t wait_return{};
    std::uint64_t execute_start{};
    std::uint64_t execute_end{};
    std::uint64_t present_start{};
    std::uint64_t present_end{};
    std::uint64_t signal_start{};
    std::uint64_t signal_end{};
    std::uint64_t calibration_start{};
    std::uint64_t calibration_gpu{};
    std::uint64_t calibration_cpu{};
    std::uint64_t calibration_end{};
    std::array<std::uint64_t, 6> ticks{};
    std::uint32_t tick_count{};
    std::uint32_t focused{};
    float readback_ms{};
};

struct FrameTimings {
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
    FrameCapture capture{};
};

struct FrameTimingWindow {
    FrameTimings total{};
    std::uint32_t submissions{};
    std::uint32_t gpu_frames{};
};
}
