#pragma once

#include <ioj/math_types.h>
#include <ioj/settings/space_dust.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ioj {
inline constexpr std::int32_t maximum_space_dust_particle_count{2048};

[[nodiscard]] inline auto normalise_space_dust_tuning(SpaceDustTuning tuning) noexcept
    -> SpaceDustTuning {
    tuning.particle_count = std::clamp(tuning.particle_count, 0, maximum_space_dust_particle_count);
    tuning.volume_dimensions.x() = std::max(tuning.volume_dimensions.x(), 1.0f);
    tuning.volume_dimensions.y() = std::max(tuning.volume_dimensions.y(), 1.0f);
    tuning.volume_dimensions.z() = std::max(tuning.volume_dimensions.z(), 1.0f);
    tuning.particle_size = std::max(tuning.particle_size, 0.0f);
    tuning.brightness = std::max(tuning.brightness, 0.0f);
    tuning.colour.a = 255;
    tuning.minimum_visible_speed = std::max(tuning.minimum_visible_speed, 0.0f);
    tuning.full_visible_speed =
        std::max(tuning.full_visible_speed,
                 tuning.minimum_visible_speed + std::numeric_limits<float>::epsilon());
    tuning.streak_seconds = std::max(tuning.streak_seconds, 0.0f);
    tuning.minimum_motion_pixels = std::max(tuning.minimum_motion_pixels, 0.0f);
    tuning.full_motion_pixels = std::max(
        tuning.full_motion_pixels,
        std::nextafter(tuning.minimum_motion_pixels, std::numeric_limits<float>::infinity()));
    tuning.maximum_streak_pixels = std::max(tuning.maximum_streak_pixels, 0.0f);
    tuning.volume_edge_fade_fraction = std::clamp(tuning.volume_edge_fade_fraction, 0.0f, 0.49f);
    return tuning;
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-restricted-types"
#endif
[[nodiscard]] inline auto make_translation_phase(Vector<double, 3> const location,
                                                 Vector3f const volume_dimensions) noexcept
    -> Vector3f {
    auto const positive_modulo{[](double value, double divisor) -> float {
        auto remainder{std::fmod(value, divisor)};
        if (remainder < 0.0) {
            remainder += divisor;
        }
        return static_cast<float>(remainder);
    }};

    return Vector3f{positive_modulo(location.x(), volume_dimensions.x()),
                    positive_modulo(location.y(), volume_dimensions.y()),
                    positive_modulo(location.z(), volume_dimensions.z())};
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
