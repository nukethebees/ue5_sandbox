#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>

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
    EXPECT_FALSE(LaunchOptions{}.simulated_duration);

    MainMenu menu;
    ASSERT_TRUE(menu.activate(authoring::LevelCatalogCategory::BattleViewer, {}, {}));
    for (auto const* value : {"0", "-1", "inf", "nan"}) {
        ASSERT_TRUE(menu.edit_text(MenuControl::BattleDuration, value));
        EXPECT_FALSE(menu.launch_options());
    }

    ASSERT_TRUE(menu.edit_text(MenuControl::BattleDuration, "1.25"));
    auto const options{menu.launch_options()};
    ASSERT_TRUE(options);
    ASSERT_TRUE(options->simulated_duration);
    EXPECT_DOUBLE_EQ(options->simulated_duration->seconds(), 1.25);
}

}
