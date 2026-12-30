#include "ioj/ui/graph_plot.h"
#include <ioj/frame_array.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>

TEST(GraphPlot, ResolvesRangesAndTransformsImplicitSeries) {
    std::array const y{10.0f, 20.0f, 30.0f};
    std::array<ioj::ui::graph::SeriesView, 1> const series{{{.x = {}, .y = y}}};
    std::array const valid{std::uint8_t{1}};

    auto const x_range{ioj::ui::graph::resolve_x_range(series, valid, {})};
    auto const y_range{ioj::ui::graph::resolve_y_range(series, valid, {}, x_range)};
    EXPECT_EQ(x_range, (ioj::ui::graph::Range{0.0, 2.0}));
    EXPECT_EQ(y_range, (ioj::ui::graph::Range{10.0, 30.0}));

    ioj::FrameArray<ioj::Point2f> points;
    ioj::FrameArray<ioj::Point2f> output;
    ioj::ui::graph::build_data_points(series[0], x_range, 100.0f, points);
    ioj::ui::graph::transform_points(
        points, x_range, y_range, 100.0f, 50.0f, ioj::ui::graph::Interpolation::Linear, output);
    auto const rendered{output.view()};
    ASSERT_EQ(rendered.size(), 3);
    EXPECT_EQ(rendered.front(), (ioj::Point2f{0.0f, 50.0f}));
    EXPECT_EQ(rendered.back(), (ioj::Point2f{100.0f, 0.0f}));
}

TEST(GraphPlot, StepAfterAddsTransitionPoints) {
    std::array<ioj::ui::graph::Point2f, 2> const points{{{0.0, 2.0}, {1.0, 4.0}}};
    ioj::FrameArray<ioj::Point2f> output;
    ioj::ui::graph::transform_points(points,
                                     {0.0, 1.0},
                                     {2.0, 4.0},
                                     100.0f,
                                     50.0f,
                                     ioj::ui::graph::Interpolation::StepAfter,
                                     output);
    auto const rendered{output.view()};
    ASSERT_EQ(rendered.size(), 3);
    EXPECT_EQ(rendered[1], (ioj::Point2f{100.0f, 50.0f}));
    EXPECT_EQ(rendered[2].y(), 0.0f);
}

TEST(GraphPlot, DecimationPreservesNarrowSpike) {
    std::vector<float> x(1000);
    std::vector<float> y(1000, 0.0f);
    for (std::size_t i{}; i < x.size(); ++i) {
        x[i] = static_cast<float>(i);
    }
    y[501] = 100.0f;

    ioj::FrameArray<ioj::Point2f> output;
    ioj::ui::graph::build_data_points({x, y}, {0.0, 999.0}, 32.0f, output);
    auto const points{output.view()};
    EXPECT_LE(points.size(), 66);
    EXPECT_NE(std::ranges::find(points, ioj::ui::graph::Point2f{501.0, 100.0}), points.end());
}

TEST(GraphPlot, ResolvesYRangeInsideTheFixedXWindow) {
    std::array const x{0.0f, 1.0f, 2.0f, 3.0f};
    std::array const y{100.0f, 2.0f, 3.0f, 200.0f};
    std::array<ioj::ui::graph::SeriesView, 1> const series{{{.x = x, .y = y}}};
    std::array const valid{std::uint8_t{1}};
    auto const axis{ioj::ui::graph::AxisSettings{.range_mode = ioj::ui::graph::RangeMode::Fixed,
                                                 .fixed_range = {0.5, 2.5}}};

    EXPECT_EQ(ioj::ui::graph::resolve_y_range(series, valid, {}, axis.fixed_range),
              (ioj::ui::graph::Range{2.0, 3.0}));
}

TEST(GraphPlot, HandlesConstantIncludeZeroAndInvalidRanges) {
    std::array const y{5.0f, 5.0f};
    std::array<ioj::ui::graph::SeriesView, 1> const series{{{.x = {}, .y = y}}};
    std::array const valid{std::uint8_t{1}};
    auto const include_zero{
        ioj::ui::graph::AxisSettings{.range_mode = ioj::ui::graph::RangeMode::AutoIncludeZero}};

    EXPECT_EQ(ioj::ui::graph::resolve_y_range(series, valid, include_zero, {0.0, 1.0}),
              (ioj::ui::graph::Range{0.0, 5.0}));
    EXPECT_EQ(ioj::ui::graph::resolve_y_range(series, valid, {}, {0.0, 1.0}),
              (ioj::ui::graph::Range{4.75, 5.25}));
    EXPECT_FALSE(ioj::ui::graph::is_valid_fixed_range(
        {.range_mode = ioj::ui::graph::RangeMode::Fixed, .fixed_range = {2.0, 2.0}}));
    EXPECT_FALSE(ioj::ui::graph::is_valid_fixed_range(
        {.range_mode = ioj::ui::graph::RangeMode::Fixed,
         .fixed_range = {0.0, std::numeric_limits<double>::infinity()}}));
}

TEST(GraphPlot, RetainsNeighboursAcrossFixedWindowEdges) {
    std::array const x{0.0f, 1.0f, 2.0f, 3.0f};
    std::array const y{0.0f, 1.0f, 2.0f, 3.0f};

    ioj::FrameArray<ioj::Point2f> points;
    ioj::ui::graph::build_data_points({x, y}, {1.25, 1.75}, 100.0f, points);

    EXPECT_TRUE(
        std::ranges::equal(points.view(), std::array<ioj::Point2f, 2>{{{1.0, 1.0}, {2.0, 2.0}}}));
}

TEST(GraphPlot, FindsNearestVisibleXAcrossSeries) {
    std::array const first_x{0.0f, 2.0f, 5.0f};
    std::array const first_y{1.0f, 2.0f, 3.0f};
    std::array const second_y{4.0f, 5.0f};
    std::array<ioj::ui::graph::SeriesView, 2> const series{{{first_x, first_y}, {{}, second_y}}};
    EXPECT_EQ(ioj::ui::graph::nearest_x(series, 3.1), 2.0);
    EXPECT_EQ(ioj::ui::graph::nearest_sample_index(series[0], 3.1), 1);

    std::array const non_finite_x{std::numeric_limits<float>::quiet_NaN(), 4.0f};
    EXPECT_EQ(ioj::ui::graph::nearest_sample_index({non_finite_x, second_y}, 3.1), 1);
    EXPECT_FALSE(ioj::ui::graph::nearest_sample_index({first_x, second_y}, 3.1));

    std::array const tied_x{0.0f, 2.0f};
    EXPECT_EQ(ioj::ui::graph::nearest_sample_index({tied_x, second_y}, 1.0), 0);
    std::array<ioj::ui::graph::SeriesView, 1> const tied_series{{{tied_x, second_y}}};
    EXPECT_EQ(ioj::ui::graph::nearest_x(tied_series, 1.0), 0.0);
}

TEST(GraphPlot, ValidatesPortableLayoutSettings) {
    EXPECT_TRUE(ioj::ui::graph::is_valid_layout({}));
    auto invalid{ioj::ui::graph::LayoutSettings{}};
    invalid.left_margin = -1.0f;
    EXPECT_FALSE(ioj::ui::graph::is_valid_layout(invalid));

    auto const layout{ioj::ui::graph::make_plot_layout({320.0f, 180.0f}, {})};
    EXPECT_EQ(layout.origin, (ioj::Point2f{54.0f, 12.0f}));
    EXPECT_EQ(layout.size, (ioj::Vector2f{254.0f, 142.0f}));
}

TEST(GraphPlot, BuildsReadableTicksAndSupportsInversion) {
    std::array<ioj::ui::graph::Tick, ioj::ui::graph::maximum_ticks> storage;
    auto const ticks{ioj::ui::graph::build_ticks({0.0, 10.0}, 100.0f, 5, false, storage)};
    ASSERT_EQ(ticks.size(), 6);
    EXPECT_EQ(ticks.front().value, 0.0);
    EXPECT_EQ(ticks.front().position, 0.0f);
    EXPECT_EQ(ticks.back().value, 10.0);
    EXPECT_EQ(ticks.back().position, 100.0f);

    auto const inverted{ioj::ui::graph::build_ticks({0.0, 10.0}, 100.0f, 5, true, storage)};
    EXPECT_EQ(inverted.front().position, 100.0f);
    EXPECT_EQ(inverted.back().position, 0.0f);
    EXPECT_TRUE(ioj::ui::graph::build_ticks({1.0, 1.0}, 100.0f, 5, false, storage).empty());
}
