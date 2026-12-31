#include "ioj/ui/chart_layout.h"
#include "ioj/ui/heatmap_2d.h"
#include <ioj/frame_array.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <vector>

namespace {
void build_cells(ioj::ui::heatmap_2d::GridData grid,
                 ioj::MinMax<float> range,
                 std::span<ioj::ui::Color4f const> colors,
                 ioj::ui::Vector2f size,
                 ioj::FrameArray<ioj::ui::heatmap_2d::CellGeometry>& cells) {
    using namespace ioj::ui::heatmap_2d;
    Data data;
    data.set_grid(Grid::make(std::move(grid)));
    data.set_value_range(ValidRange::make(range));
    build_cell_geometry(data, colors, size, cells);
}
auto grayscale_stops() -> std::vector<ioj::ui::heatmap_2d::ColorStop> {
    return {{.position = 0.0f, .color = {0.0f, 0.0f, 0.0f, 1.0f}},
            {.position = 1.0f, .color = {1.0f, 1.0f, 1.0f, 1.0f}}};
}
}

TEST(Heatmap2D, ValidatesGridsRangesDomainsAndColorStops) {
    using namespace ioj::ui::heatmap_2d;
    EXPECT_TRUE(Grid::try_make({}));
    EXPECT_TRUE(Grid::try_make({2, 2, {0.0f, 1.0f, 2.0f, 3.0f}}));
    EXPECT_FALSE(Grid::try_make({2, 2, {0.0f, 1.0f}}));
    EXPECT_FALSE(Grid::try_make({.columns = 2, .rows = 0, .values = {}}));
    EXPECT_TRUE(ValidRange::try_make({-1.0f, 1.0f}));
    EXPECT_FALSE(ValidRange::try_make({1.0f, 1.0f}));
    EXPECT_TRUE(ValidDomain::try_make({{-1.0f, 1.0f}, {-2.0f, 2.0f}}));
    EXPECT_FALSE(ValidDomain::try_make({{1.0f, -1.0f}, {-2.0f, 2.0f}}));
    EXPECT_TRUE(is_valid_color_stops(grayscale_stops()));
    EXPECT_FALSE(is_valid_color_stops({{{0.0f, {}}, {0.8f, {}}}}));
}

TEST(Heatmap2D, BuildsColorLookupTable) {
    ioj::FrameArray<ioj::ui::Color4f> storage;
    ioj::ui::heatmap_2d::build_color_lut(grayscale_stops(), storage, 5);
    auto const lut{storage.view()};
    ASSERT_EQ(lut.size(), 5);
    EXPECT_EQ(lut.front(), (ioj::ui::Color4f{0.0f, 0.0f, 0.0f, 1.0f}));
    EXPECT_EQ(lut[2], (ioj::ui::Color4f{0.5f, 0.5f, 0.5f, 1.0f}));
    EXPECT_EQ(lut.back(), (ioj::ui::Color4f{1.0f, 1.0f, 1.0f, 1.0f}));
}

TEST(Heatmap2D, BuildsBottomUpVisibleCellGeometry) {
    using namespace ioj::ui::heatmap_2d;
    GridData const grid{2, 2, {1.0f, 2.0f, 3.0f, 4.0f}};
    ioj::FrameArray<ioj::ui::Color4f> lut;
    build_color_lut(grayscale_stops(), lut, 5);
    ioj::FrameArray<CellGeometry> cells;
    build_cells(grid, {0.0f, 4.0f}, lut, {100.0f, 80.0f}, cells);
    ASSERT_EQ(cells.size(), 4);
    EXPECT_EQ(cells[0].size, (ioj::ui::Vector2f{50.0f, 40.0f}));
    EXPECT_FLOAT_EQ(cells[0].position.y(), 40.0f);
    EXPECT_FLOAT_EQ(cells[2].position.y(), 0.0f);
    EXPECT_EQ(cells[3].color, (ioj::ui::Color4f{1.0f, 1.0f, 1.0f, 1.0f}));

    GridData const sparse{3, 1, {0.0f, std::numeric_limits<float>::quiet_NaN(), 2.0f}};
    build_cells(sparse, {0.0f, 1.0f}, lut, {90.0f, 30.0f}, cells);
    ASSERT_EQ(cells.size(), 1);
    EXPECT_EQ(cells[0].position, (ioj::ui::Vector2f{60.0f, 0.0f}));
    EXPECT_EQ(cells[0].color, (ioj::ui::Color4f{1.0f, 1.0f, 1.0f, 1.0f}));
}

TEST(Heatmap2D, RestartsIndicesForTheFirstCellAfterAMaximumSizeBatch) {
    using namespace ioj::ui::heatmap_2d;
    std::vector<CellGeometry> cells(maximum_cells_per_batch + 1U);

    ioj::ui::Vector2f const origin{10.0f, 20.0f};
    auto const batches{build_mesh_batches(cells, origin)};

    ASSERT_EQ(batches.size(), 2);
    ASSERT_EQ(batches[0].vertices.size(), maximum_cells_per_batch * 4U);
    EXPECT_EQ(batches[0].vertices[0].position, origin);
    EXPECT_EQ(batches[0].indices.size(), maximum_cells_per_batch * 6U);
    EXPECT_EQ(batches[0].indices[batches[0].indices.size() - 1],
              std::numeric_limits<std::uint16_t>::max());
    ASSERT_EQ(batches[1].vertices.size(), 4);
    ASSERT_EQ(batches[1].indices.size(), 6);
    EXPECT_TRUE(std::ranges::equal(batches[1].indices,
                                   (std::vector<std::uint16_t>{0U, 1U, 2U, 0U, 2U, 3U})));
}

TEST(Heatmap2D, ReservesAxisLabelsOrUsesBarePaddedArea) {
    using namespace ioj::ui::chart_layout;
    Options settings{.padding = {10.0f, 10.0f, 10.0f, 10.0f},
                     .axis_thickness = 1.0f,
                     .label_area_height = 20.0f,
                     .y_label_area_width = 36.0f};
    auto const axes{make_layout({200.0f, 100.0f}, *Settings::try_make(settings))};
    EXPECT_EQ(axes.plot_origin, (ioj::ui::Vector2f{47.0f, 10.0f}));
    EXPECT_EQ(axes.plot_size, (ioj::ui::Vector2f{143.0f, 59.0f}));
    settings.show_axes = false;
    auto const bare{make_layout({200.0f, 100.0f}, *Settings::try_make(settings))};
    EXPECT_EQ(bare.plot_origin, (ioj::ui::Vector2f{10.0f, 10.0f}));
    EXPECT_EQ(bare.plot_size, (ioj::ui::Vector2f{180.0f, 80.0f}));
    EXPECT_FLOAT_EQ(bare.label_area_height, 0.0f);
}

TEST(Heatmap2D, OwnsRejectsAndClearsGridSnapshots) {
    using namespace ioj::ui::heatmap_2d;
    Data data;
    GridData grid{2, 1, {1.0f, 2.0f}};
    data.set_grid(Grid::make(grid));
    grid.values[0] = 100.0f;
    EXPECT_FLOAT_EQ(data.grid().values[0], 1.0f);
    data.set_grid(Grid::make({1, 1, {3.0f}}));
    EXPECT_FALSE(Grid::try_make({2, 2, {9.0f}}));
    EXPECT_EQ(data.grid().values, (std::vector<float>{3.0f}));
    data.clear_grid();
    EXPECT_TRUE(data.grid().values.empty());
}
