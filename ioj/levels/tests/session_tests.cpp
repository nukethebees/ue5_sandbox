#include <ioj/duration.h>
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

    MainMenu menu;
    ASSERT_TRUE(menu.activate(authoring::LevelCatalogCategory::BattleViewer, {}));
    auto duration{Duration::make(1.0)};
    ASSERT_TRUE(menu.launch_options(duration));
    EXPECT_DOUBLE_EQ(duration.seconds(), 0.0);

    for (auto const* value : {"0", "-1", "inf", "nan"}) {
        ASSERT_TRUE(menu.edit_text(MenuControl::BattleDuration, value));
        EXPECT_FALSE(menu.launch_options(duration));
    }

    ASSERT_TRUE(menu.edit_text(MenuControl::BattleDuration, "1.25"));
    ASSERT_TRUE(menu.launch_options(duration));
    EXPECT_DOUBLE_EQ(duration.seconds(), 1.25);

    ASSERT_TRUE(menu.activate(authoring::LevelCatalogCategory::Playable, {}));
    ASSERT_TRUE(menu.launch_options(duration));
    EXPECT_DOUBLE_EQ(duration.seconds(), 0.0);
}

}
