#include "motion_kernels.h"

#include <hwy/highway.h>

#if HWY_TARGET != HWY_AVX2
#error Unsupported Highway motion target
#endif

HWY_BEFORE_NAMESPACE();
namespace ioj::sim::motion {
void advance_avx2(std::span<double> positions, std::span<double const> velocities, double dt) {
    namespace hn = hwy::HWY_NAMESPACE;
    constexpr hn::ScalableTag<double> lanes{};
    auto const step{hn::Set(lanes, dt)};
    auto const width{hn::Lanes(lanes)};
    auto const count{positions.size()};
    std::size_t row{};
    for (; row + width <= count; row += width) {
        auto const p{hn::LoadU(lanes, positions.data() + row)};
        auto const v{hn::LoadU(lanes, velocities.data() + row)};
        hn::StoreU(p + v * step, lanes, positions.data() + row);
    }
    for (; row < count; ++row) {
        positions[row] += velocities[row] * dt;
    }
}
}
HWY_AFTER_NAMESPACE();
