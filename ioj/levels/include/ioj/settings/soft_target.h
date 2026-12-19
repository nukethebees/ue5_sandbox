#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"
#include "ioj/srgb_colour.h"

#include <array>
#include <string_view>
namespace ioj::settings {
struct SoftTarget {
    static constexpr std::array<std::string_view, 15> member_names{
        "neutral_colour",
        "in_range_colour",
        "acquisition_radius_pixels",
        "retention_radius_pixels",
        "centre_tie_radius_pixels",
        "switch_improvement_ratio",
        "range_transition_start_multiplier",
        "minimum_radius_pixels",
        "maximum_radius_pixels",
        "bounds_padding_pixels",
        "bracket_start_radius_multiplier",
        "opacity",
        "pulse_opacity_boost",
        "pulse_duration",
        "fade_out_duration"};
    bool operator==(SoftTarget const&) const = default;
    SrgbColour neutral_colour{183, 178, 164};
    SrgbColour in_range_colour{214, 167, 59};
    float acquisition_radius_pixels{72.0f};
    float retention_radius_pixels{96.0f};
    float centre_tie_radius_pixels{4.0f};
    float switch_improvement_ratio{0.75f};
    float range_transition_start_multiplier{4.0f};
    float minimum_radius_pixels{28.0f};
    float maximum_radius_pixels{96.0f};
    float bounds_padding_pixels{10.0f};
    float bracket_start_radius_multiplier{2.5f};
    float opacity{0.7f};
    float pulse_opacity_boost{0.08f};
    ioj::NonNegativeFinite<float> pulse_duration{0.15f};
    ioj::NonNegativeFinite<float> fade_out_duration{0.15f};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::SoftTarget> {
    static constexpr std::string_view tag{"soft-target"};
    static constexpr std::array<std::string_view, 15> field_names{
        "neutral-colour",
        "in-range-colour",
        "acquisition-radius-pixels",
        "retention-radius-pixels",
        "centre-tie-radius-pixels",
        "switch-improvement-ratio",
        "range-transition-start-multiplier",
        "minimum-radius-pixels",
        "maximum-radius-pixels",
        "bounds-padding-pixels",
        "bracket-start-radius-multiplier",
        "opacity",
        "pulse-opacity-boost",
        "pulse-duration",
        "fade-out-duration"};
};
template <>
struct TypeReader<settings::SoftTarget>;
} // namespace ioj::s7
