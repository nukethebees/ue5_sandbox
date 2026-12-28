#pragma once

#include <chrono>
#include <ratio>

namespace ioj {
using FrameMilliseconds = std::chrono::duration<float, std::milli>;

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
};
}
