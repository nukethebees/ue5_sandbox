#include <ioj/presentation/sparks.h>

#include <ioj/settings/spark_settings.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ioj::presentation {
auto normalize_spark_renderer_settings(SparkRendererSettings settings) -> SparkRendererSettings {
    SparkRendererSettings const defaults;
    settings.capacity = std::clamp(settings.capacity, 1, 1000000);
    settings.maximum_draw_distance = std::isfinite(settings.maximum_draw_distance)
                                       ? std::max(0.f, settings.maximum_draw_distance)
                                       : defaults.maximum_draw_distance;
    settings.acceleration =
        is_finite(settings.acceleration) ? settings.acceleration : defaults.acceleration;
    settings.minimum_thickness_pixels = std::isfinite(settings.minimum_thickness_pixels)
                                          ? std::max(0.f, settings.minimum_thickness_pixels)
                                          : defaults.minimum_thickness_pixels;
    settings.maximum_thickness_pixels = std::isfinite(settings.maximum_thickness_pixels)
                                          ? settings.maximum_thickness_pixels
                                          : defaults.maximum_thickness_pixels;
    settings.maximum_thickness_pixels =
        std::max(settings.minimum_thickness_pixels, settings.maximum_thickness_pixels);
    settings.maximum_length_pixels = std::isfinite(settings.maximum_length_pixels)
                                       ? std::max(0.f, settings.maximum_length_pixels)
                                       : defaults.maximum_length_pixels;
    return settings;
}

auto spark_particle_count(SparkBurst const& burst) -> std::int32_t {
    auto const& emission{burst.emission};
    auto const& style{burst.style};
    auto const valid{style.count > 0 && is_finite(emission.location) &&
                     is_finite(emission.direction) && is_finite(emission.colour) &&
                     std::isfinite(style.intensity) && style.intensity > 0.f &&
                     std::isfinite(style.spread_angle_degrees) &&
                     std::isfinite(style.streak_time) && style.lifetime.max() > 0.f};
    return valid ? style.count : 0;
}
}
