#pragma once

#include <span>

namespace ioj::sim::motion {
void advance_avx2(std::span<float> positions, std::span<float const> velocities, float dt);
}
