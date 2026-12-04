#pragma once

namespace ioj::presentation {
struct CapitalExplosionTiming {
    constexpr auto small_delay(int index) const -> float {
        return interval * static_cast<float>(index);
    }

    constexpr auto main_delay() const -> float {
        return small_count > 0 ? small_delay(small_count - 1) + finale_delay : 0.f;
    }

    int small_count;
    float interval;
    float finale_delay;
};
}
