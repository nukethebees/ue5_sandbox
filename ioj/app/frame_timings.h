#pragma once

#include <chrono>
#include <ratio>

namespace ioj {
using FrameMilliseconds = std::chrono::duration<float, std::milli>;

struct FrameTimings {
    float frame_ms{};
    float simulation_ms{};
    float extraction_ms{};
    float tlas_prep_ms{};
    float frame_wait_ms{};
};
}
