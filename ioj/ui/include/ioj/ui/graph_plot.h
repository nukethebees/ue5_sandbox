#pragma once

#include <ioj/frame_array.h>
#include <ioj/min_max.h>
#include <ioj/vector_value_math.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ioj::ui::graph {
enum class RangeMode : std::uint8_t {
    Auto,
    AutoIncludeZero,
    Fixed,
};

enum class Interpolation : std::uint8_t {
    Linear,
    StepAfter,
};

using Range = MinMax<double>;

struct AxisSettings {
    RangeMode range_mode{RangeMode::Auto};
    Range fixed_range{};
};

struct SeriesView {
    std::span<float const> x;
    std::span<float const> y;
};

using Point2f = ioj::Point2f;

struct LayoutSettings {
    float desired_width{320.0f};
    float desired_height{180.0f};
    float left_margin{54.0f};
    float right_margin{12.0f};
    float top_margin{12.0f};
    float bottom_margin{26.0f};
    std::int32_t target_x_ticks{6};
    std::int32_t target_y_ticks{5};
};

struct PlotLayout {
    Point2f origin{};
    Point2f size{};
};

struct Tick {
    double value{};
    float position{};
};
inline constexpr std::size_t maximum_ticks{64};

[[nodiscard]] auto is_valid_fixed_range(AxisSettings axis) noexcept -> bool;
[[nodiscard]] auto is_valid_series(SeriesView series) noexcept -> bool;
[[nodiscard]] auto is_valid_layout(LayoutSettings settings) noexcept -> bool;
[[nodiscard]] auto make_plot_layout(Point2f extent, LayoutSettings settings) noexcept -> PlotLayout;
[[nodiscard]] auto nearest_sample_index(SeriesView series, double x) noexcept
    -> std::optional<std::size_t>;
[[nodiscard]] auto nearest_x(std::span<SeriesView const> series, double x) noexcept
    -> std::optional<double>;
[[nodiscard]] auto build_ticks(Range range,
                               float extent,
                               std::int32_t target_count,
                               bool invert,
                               std::span<Tick, maximum_ticks> storage) -> std::span<Tick const>;
[[nodiscard]] auto resolve_x_range(std::span<SeriesView const> series,
                                   std::span<std::uint8_t const> valid_series,
                                   AxisSettings axis) noexcept -> Range;
[[nodiscard]] auto resolve_y_range(std::span<SeriesView const> series,
                                   std::span<std::uint8_t const> valid_series,
                                   AxisSettings axis,
                                   Range x_range) noexcept -> Range;
void build_data_points(SeriesView series,
                       Range x_range,
                       float plot_width,
                       FrameArray<Point2f>& result);
// Input points must not alias the output buffer.
void transform_points(std::span<Point2f const> points,
                      Range x_range,
                      Range y_range,
                      float plot_width,
                      float plot_height,
                      Interpolation interpolation,
                      FrameArray<Point2f>& result);
}
