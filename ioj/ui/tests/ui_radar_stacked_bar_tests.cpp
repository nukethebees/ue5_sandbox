#include "ioj/ui/radar_2d.h"
#include "ioj/ui/stacked_bar_chart.h"

#include <gtest/gtest.h>

#include <array>
#include <limits>

TEST(Radar2D, MapsCentreEdgesRangesAndAspectRatios) {
    using namespace ioj::ui::radar_2d;
    auto const layout{make_layout({200.0f, 100.0f}, 10.0f)};
    EXPECT_EQ(layout.origin, (ioj::ui::Vector2f{50.0f, 0.0f}));
    EXPECT_EQ(layout.size, (ioj::ui::Vector2f{100.0f, 100.0f}));
    EXPECT_EQ(to_local({0.0f, 0.0f}, layout), (ioj::ui::Vector2f{100.0f, 50.0f}));
    EXPECT_EQ(to_local({10.0f, 0.0f}, layout), (ioj::ui::Vector2f{150.0f, 50.0f}));
    EXPECT_EQ(to_local({-10.0f, 0.0f}, layout), (ioj::ui::Vector2f{50.0f, 50.0f}));
    EXPECT_EQ(to_local({0.0f, 10.0f}, layout), (ioj::ui::Vector2f{100.0f, 0.0f}));
    EXPECT_EQ(to_local({0.0f, -10.0f}, layout), (ioj::ui::Vector2f{100.0f, 100.0f}));

    auto const square{make_layout({100.0f, 100.0f}, 20.0f)};
    auto const tall{make_layout({100.0f, 200.0f}, 20.0f)};
    EXPECT_FLOAT_EQ(square.pixels_per_unit, 2.5f);
    EXPECT_EQ(to_local({10.0f, 0.0f}, square), (ioj::ui::Vector2f{75.0f, 50.0f}));
    EXPECT_EQ(tall.origin, (ioj::ui::Vector2f{0.0f, 50.0f}));
    EXPECT_EQ(tall.centre, (ioj::ui::Vector2f{50.0f, 100.0f}));
}

TEST(Radar2D, HandlesInvalidLayoutInputsSafely) {
    using namespace ioj::ui::radar_2d;
    auto const zero{make_layout({0.0f, 100.0f}, 10.0f)};
    auto const invalid{make_layout({100.0f, 100.0f}, 0.0f)};
    EXPECT_FLOAT_EQ(zero.pixels_per_unit, 0.0f);
    EXPECT_FLOAT_EQ(invalid.pixels_per_unit, 0.0f);
    EXPECT_EQ(to_local({10.0f, 10.0f}, zero), zero.centre);
    EXPECT_FALSE(is_valid_extent({0.0f, 6.0f}));
    EXPECT_TRUE(is_valid_extent({6.0f, 6.0f}));
}

TEST(StackedBarChart, CalculatesPositiveTotalsAndMaximum) {
    using namespace ioj::ui::stacked_bar_chart;
    std::array const first{10.0f,
                           -5.0f,
                           20.0f,
                           0.0f,
                           std::numeric_limits<float>::quiet_NaN(),
                           std::numeric_limits<float>::infinity()};
    std::array const second{5.0f, 15.0f};
    std::array const bars{Bar{first}, Bar{second}};
    EXPECT_FLOAT_EQ(bar_total(bars[0]), 30.0f);
    EXPECT_FLOAT_EQ(maximum_total(bars), 30.0f);
}

TEST(StackedBarChart, BuildsBottomUpOrderedGeometry) {
    using namespace ioj::ui::stacked_bar_chart;
    std::array const first{10.0f, 20.0f};
    std::array const second{15.0f};
    std::array const bars{Bar{first}, Bar{second}};
    Geometry geometry;
    build_geometry(bars, {100.0f, 120.0f}, 10.0f, geometry);
    ASSERT_EQ(geometry.segments.num(), 3);
    EXPECT_FLOAT_EQ(geometry.maximum_total, 30.0f);
    EXPECT_FLOAT_EQ(geometry.slot_width, 50.0f);
    EXPECT_FLOAT_EQ(geometry.bar_width, 40.0f);
    EXPECT_EQ(geometry.segments[0].segment_index, 0);
    EXPECT_FLOAT_EQ(geometry.segments[0].size.y(), 40.0f);
    EXPECT_FLOAT_EQ(geometry.segments[0].position.y(), 80.0f);
    EXPECT_EQ(geometry.segments[1].segment_index, 1);
    EXPECT_FLOAT_EQ(geometry.segments[1].size.y(), 80.0f);
    EXPECT_FLOAT_EQ(geometry.segments[1].position.y(), 0.0f);
    EXPECT_FLOAT_EQ(geometry.segments[2].size.y(), 60.0f);
    EXPECT_FLOAT_EQ(geometry.segments[2].position.y(), 60.0f);
}

TEST(StackedBarChart, SkipsInvalidSegmentsAndHandlesZeroData) {
    using namespace ioj::ui::stacked_bar_chart;
    std::array const values{-10.0f, 5.0f, -1.0f, 5.0f};
    Geometry geometry;
    build_geometry(std::array{Bar{values}}, {20.0f, 100.0f}, 0.0f, geometry);
    ASSERT_EQ(geometry.segments.num(), 2);
    EXPECT_EQ(geometry.segments[0].segment_index, 1);
    EXPECT_EQ(geometry.segments[1].segment_index, 3);
    EXPECT_FLOAT_EQ(geometry.segments[0].position.y(), 50.0f);
    EXPECT_FLOAT_EQ(geometry.segments[1].position.y(), 0.0f);

    std::array const zero{0.0f, -2.0f};
    build_geometry(std::array{Bar{zero}}, {100.0f, 100.0f}, 8.0f, geometry);
    EXPECT_TRUE(geometry.segments.is_empty());
    EXPECT_FLOAT_EQ(geometry.slot_width, 100.0f);
}
