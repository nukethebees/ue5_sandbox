#pragma once

#include "ioj/ui/types.h"
#include <ioj/frame_array.h>

#include <cstdint>
#include <limits>
#include <span>

namespace ioj::ui::stacked_bar_chart {
inline constexpr std::uint32_t invalid_index{std::numeric_limits<std::uint32_t>::max()};
struct SegmentGeometry {
    std::uint32_t bar_index{invalid_index};
    std::uint32_t segment_index{invalid_index};
    Vector2f position{};
    Vector2f size{};
};

struct Geometry {
    FrameArray<SegmentGeometry> segments;
    float maximum_total{};
    float slot_width{};
    float bar_width{};
};

using Bar = std::span<float const>;

[[nodiscard]] auto bar_total(std::span<float const> values) noexcept -> float;
[[nodiscard]] auto maximum_total(std::span<Bar const> bars) noexcept -> float;
void build_geometry(std::span<Bar const> bars, Vector2f plot_size, float bar_gap, Geometry& result);

}
