#pragma once

#include "ioj/s7/record_schema.h"
#include "ioj/settings/spark_settings.h"

#include <array>
#include <string_view>
namespace ioj::settings {
struct LaserPresentation {
    static constexpr std::array<std::string_view, 3> member_names{
        "impact_sparks", "min_cull_distance", "max_cull_distance"};
    bool operator==(LaserPresentation const&) const = default;
    presentation::SparkBurstStyle impact_sparks{};
    float min_cull_distance{0.0f};
    float max_cull_distance{50000.0f};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::LaserPresentation> {
    static constexpr std::string_view tag{"laser-projectiles-presentation"};
    static constexpr std::array<std::string_view, 3> field_names{
        "impact-sparks", "min-cull-distance", "max-cull-distance"};
};
template <>
struct TypeReader<settings::LaserPresentation>;
} // namespace ioj::s7
