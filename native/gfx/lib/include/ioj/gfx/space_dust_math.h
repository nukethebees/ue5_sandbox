#pragma once

#include <ioj/math_types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ioj::space_dust {
inline constexpr std::int32_t maximum_particle_count{2048};

struct Tuning {
    std::int32_t particle_count{96};
    std::uint32_t random_seed{1337};
    Vector3f volume_dimensions{Vector3f{16000.0f, 12000.0f, 8000.0f}};
    float particle_size{8.0f};
    float brightness{0.35f};
    Vector3f colour{Vector3f{0.82f, 0.9f, 1.0f}};
    float minimum_visible_speed{100.0f};
    float full_visible_speed{2000.0f};
    float streak_seconds{0.0125f};
    float minimum_motion_pixels{0.75f};
    float full_motion_pixels{4.0f};
    float maximum_streak_pixels{24.0f};
    float volume_edge_fade_fraction{0.15f};
};

using WorldLocation = Vector<double, 3>;

[[nodiscard]] inline auto normalise_tuning(Tuning tuning) noexcept -> Tuning {
    tuning.particle_count = std::clamp(tuning.particle_count, 0, maximum_particle_count);
    tuning.volume_dimensions.x() = std::max(tuning.volume_dimensions.x(), 1.0f);
    tuning.volume_dimensions.y() = std::max(tuning.volume_dimensions.y(), 1.0f);
    tuning.volume_dimensions.z() = std::max(tuning.volume_dimensions.z(), 1.0f);
    tuning.particle_size = std::max(tuning.particle_size, 0.0f);
    tuning.brightness = std::max(tuning.brightness, 0.0f);
    tuning.colour.x() = std::max(tuning.colour.x(), 0.0f);
    tuning.colour.y() = std::max(tuning.colour.y(), 0.0f);
    tuning.colour.z() = std::max(tuning.colour.z(), 0.0f);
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

[[nodiscard]] inline auto positive_modulo(double const value, double const divisor) noexcept
    -> float {
    auto remainder{std::fmod(value, divisor)};
    if (remainder < 0.0) {
        remainder += divisor;
    }
    return static_cast<float>(remainder);
}

[[nodiscard]] inline auto make_translation_phase(WorldLocation const world_location,
                                                 Vector3f const volume_dimensions) noexcept
    -> Vector3f {
    return Vector3f{positive_modulo(world_location.x(), volume_dimensions.x()),
                    positive_modulo(world_location.y(), volume_dimensions.y()),
                    positive_modulo(world_location.z(), volume_dimensions.z())};
}
}
