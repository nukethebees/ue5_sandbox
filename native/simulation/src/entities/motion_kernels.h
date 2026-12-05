#pragma once

#include <span>

namespace ioj::sim::motion {
void advance_avx2(std::span<double> positions, std::span<double const> velocities, double dt);
}
