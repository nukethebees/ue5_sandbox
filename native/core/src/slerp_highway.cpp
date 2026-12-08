#include "ioj/rotator_math.h"

#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "slerp_highway.cpp"
#include <hwy/foreach_target.h>
// Highway's per-target headers must follow foreach_target.
#include <hwy/contrib/math/math-inl.h>
#include <hwy/highway.h>

#include <cstddef>

HWY_BEFORE_NAMESPACE();
namespace ioj::HWY_NAMESPACE {
namespace hn = hwy::HWY_NAMESPACE;

template <typename D>
HWY_INLINE void slerp_block(D lanes,
                            std::array<std::span<float>, 4> const& current,
                            std::array<std::span<float const>, 4> const& desired,
                            float fraction,
                            std::size_t row) {
    auto const ax{hn::LoadU(lanes, current[0].data() + row)};
    auto const ay{hn::LoadU(lanes, current[1].data() + row)};
    auto const az{hn::LoadU(lanes, current[2].data() + row)};
    auto const aw{hn::LoadU(lanes, current[3].data() + row)};
    auto const bx{hn::LoadU(lanes, desired[0].data() + row)};
    auto const by{hn::LoadU(lanes, desired[1].data() + row)};
    auto const bz{hn::LoadU(lanes, desired[2].data() + row)};
    auto const bw{hn::LoadU(lanes, desired[3].data() + row)};

    auto const dot{(ax * bx + ay * by) + (az * bz + aw * bw)};
    auto const cosine{hn::Abs(dot)};
    auto const close{hn::Gt(cosine, hn::Set(lanes, 0.9995f))};
    auto weight_a{hn::Set(lanes, 1.f - fraction)};
    auto weight_b{hn::Set(lanes, fraction)};
    auto const one{hn::Set(lanes, 1.f)};
    if (!hn::AllTrue(lanes, close)) {
        auto const angle{hn::Acos(lanes, hn::Min(cosine, one))};
        // The common 1/sin(angle) factor cancels when the result is normalised.
        weight_a = hn::IfThenElse(close, weight_a, hn::Sin(lanes, weight_a * angle));
        weight_b = hn::IfThenElse(close, weight_b, hn::Sin(lanes, weight_b * angle));
    }

    weight_b = hn::IfThenElse(hn::Lt(dot, hn::Zero(lanes)), hn::Neg(weight_b), weight_b);
    auto const x{ax * weight_a + bx * weight_b};
    auto const y{ay * weight_a + by * weight_b};
    auto const z{az * weight_a + bz * weight_b};
    auto const w{aw * weight_a + bw * weight_b};
    auto const inverse_length{one / hn::Sqrt((x * x + y * y) + (z * z + w * w))};
    hn::StoreU(x * inverse_length, lanes, current[0].data() + row);
    hn::StoreU(y * inverse_length, lanes, current[1].data() + row);
    hn::StoreU(z * inverse_length, lanes, current[2].data() + row);
    hn::StoreU(w * inverse_length, lanes, current[3].data() + row);
}

void slerp_rows(std::array<std::span<float>, 4> const& current,
                std::array<std::span<float const>, 4> const& desired,
                float fraction) {
    hn::ScalableTag<float> const lanes{};
    auto const width{hn::Lanes(lanes)};
    auto const count{current[0].size()};
    std::size_t row{};
    for (; row + width <= count; row += width) {
        slerp_block(lanes, current, desired, fraction, row);
    }
    for (; row < count; ++row) {
        slerp_block(hn::CappedTag<float, 1>{}, current, desired, fraction, row);
    }
}
}
HWY_AFTER_NAMESPACE();

#if HWY_ONCE
namespace ioj {
HWY_EXPORT(slerp_rows);

void slerp_shortest_in_place(std::array<std::span<float>, 4> const& current,
                             std::array<std::span<float const>, 4> const& desired,
                             float fraction) noexcept {
    HWY_DYNAMIC_DISPATCH(slerp_rows)(current, desired, fraction);
}
}
#endif
