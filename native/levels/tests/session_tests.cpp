#include <ioj/levels/launch_options.h>
#include <ioj/menu/player_menu.h>

#include <gtest/gtest.h>

#include <limits>

namespace ioj::session::tests {
using namespace levels;
TEST(LaunchOptions, ValidatesTimeScaleAndOptionalDuration) {
    for (auto const value : {0.25, 1.0, 100.0}) {
        EXPECT_TRUE(launch::TimeScale::try_make(value));
    }
    for (auto const value : {0.0,
                             -1.0,
                             100.0001,
                             std::numeric_limits<double>::infinity(),
                             std::numeric_limits<double>::quiet_NaN()}) {
        EXPECT_FALSE(launch::TimeScale::try_make(value));
    }
    EXPECT_FALSE(LaunchOptions{}.simulated_duration_seconds);
    EXPECT_FALSE(LaunchOptions{}.requested_time_scale);

    for (auto const value : {0.0,
                             -1.0,
                             std::numeric_limits<double>::infinity(),
                             std::numeric_limits<double>::quiet_NaN()}) {
        EXPECT_FALSE(PositiveFinite<double>::try_make(value));
    }

    MenuPresentation menu{};
    menu.category = authoring::LevelCatalogCategory::Playable;
    auto options{menu.launch_options()};
    ASSERT_TRUE(options);
    EXPECT_FALSE(options->requested_time_scale);

    menu.category = authoring::LevelCatalogCategory::BattleViewer;
    menu.viewer_speed = "0.5";
    options = menu.launch_options();
    ASSERT_TRUE(options && options->requested_time_scale);
    EXPECT_EQ(options->requested_time_scale->get(), 0.5);

    menu.category = authoring::LevelCatalogCategory::Benchmark;
    menu.benchmark_speed = "25";
    options = menu.launch_options();
    ASSERT_TRUE(options && options->requested_time_scale);
    EXPECT_EQ(options->requested_time_scale->get(), 25.0);
}

}
