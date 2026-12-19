#pragma once

#include "ioj/math_types.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/spark_scalar_range.h"

#include <array>
#include <cstdint>
#include <string_view>
namespace ioj::presentation {
struct SparkRendererSettings {
    static constexpr std::array<std::string_view, 6> member_names{"capacity",
                                                                  "maximum_draw_distance",
                                                                  "acceleration",
                                                                  "minimum_thickness_pixels",
                                                                  "maximum_thickness_pixels",
                                                                  "maximum_length_pixels"};
    bool operator==(SparkRendererSettings const&) const = default;
    std::int32_t capacity{100000};
    float maximum_draw_distance{2e+05f};
    Vector3f acceleration{0.f, 0.f, -980.f};
    float minimum_thickness_pixels{0.75f};
    float maximum_thickness_pixels{12.0f};
    float maximum_length_pixels{128.0f};
};
struct SparkBurstStyle {
    static constexpr std::array<std::string_view, 7> member_names{
        "count", "speed", "lifetime", "size", "intensity", "spread_angle_degrees", "streak_time"};
    bool operator==(SparkBurstStyle const&) const = default;
    std::int32_t count{16};
    SparkScalarRange speed{3000.f, 10000.f};
    SparkScalarRange lifetime{0.08f, 0.25f};
    SparkScalarRange size{4.f, 12.f};
    float intensity{20.0f};
    float spread_angle_degrees{90.0f};
    float streak_time{0.025f};
};
} // namespace ioj::presentation
namespace ioj::s7 {
template <>
struct RecordSchema<presentation::SparkRendererSettings> {
    static constexpr std::string_view tag{"gpu-sparks"};
    static constexpr std::array<std::string_view, 6> field_names{"capacity",
                                                                 "maximum-draw-distance",
                                                                 "acceleration",
                                                                 "minimum-thickness-pixels",
                                                                 "maximum-thickness-pixels",
                                                                 "maximum-length-pixels"};
};
template <>
struct TypeReader<presentation::SparkRendererSettings>;
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<presentation::SparkBurstStyle> {
    static constexpr std::string_view tag{"impact-sparks"};
    static constexpr std::array<std::string_view, 7> field_names{
        "count", "speed", "lifetime", "size", "intensity", "spread-angle-degrees", "streak-time"};
};
template <>
struct TypeReader<presentation::SparkBurstStyle>;
} // namespace ioj::s7
