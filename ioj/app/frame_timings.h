#pragma once

#include <chrono>
#include <ratio>

namespace ioj {
using FrameMilliseconds = std::chrono::duration<float, std::milli>;

struct FrameTimings {
    float frame_ms{};
    float simulation_ms{};
    float extraction_ms{};
    float tlas_ms{};
    float swapchain_wait_ms{};
};
}
