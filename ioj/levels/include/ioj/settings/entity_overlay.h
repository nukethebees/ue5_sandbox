#pragma once

#include "ioj/s7/record_schema.h"
#include "ioj/settings/soft_target.h"
#include "ioj/srgb_colour.h"
#include "ioj/vector.h"

#include <array>
#include <string_view>
namespace ioj::settings {
struct EntityOverlay {
    static constexpr std::array<std::string_view, 10> member_names{"background_colour",
                                                                   "fill_colour",
                                                                   "maximum_range",
                                                                   "bar_size_pixels",
                                                                   "screen_offset_pixels",
                                                                   "minimum_bar_scale",
                                                                   "maximum_bar_scale",
                                                                   "inset_pixels",
                                                                   "maximum_inset_height_ratio",
                                                                   "soft_target"};
    bool operator==(EntityOverlay const&) const = default;
    SrgbColour background_colour{39, 39, 39, 217};
    SrgbColour fill_colour{89, 237, 124};
    float maximum_range{1e+06f};
    ioj::Vector<float, 2> bar_size_pixels{64.0, 8.0};
    ioj::Vector<float, 2> screen_offset_pixels{0.0, -24.0};
    float minimum_bar_scale{0.5f};
    float maximum_bar_scale{2.0f};
    float inset_pixels{1.0f};
    float maximum_inset_height_ratio{0.4f};
    SoftTarget soft_target{};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::EntityOverlay> {
    static constexpr std::string_view tag{"entity-overlay"};
    static constexpr std::array<std::string_view, 10> field_names{"background-colour",
                                                                  "fill-colour",
                                                                  "maximum-range",
                                                                  "bar-size-pixels",
                                                                  "screen-offset-pixels",
                                                                  "minimum-bar-scale",
                                                                  "maximum-bar-scale",
                                                                  "inset-pixels",
                                                                  "maximum-inset-height-ratio",
                                                                  "soft-target"};
};
template <>
struct TypeReader<settings::EntityOverlay>;
} // namespace ioj::s7
