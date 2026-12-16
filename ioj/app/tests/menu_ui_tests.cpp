#include "app/menu_ui.h"
#include <ioj/host/menu_frame.h>
#include <ioj/menu/player_menu.h>
#include <ioj/settings/screen_resolution.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>

namespace ioj::tests {
TEST(MenuUi, MainAndPauseHaveTexturedGeometry) {
    MenuUi ui;
    for (auto const screen : {MenuScreen::Main, MenuScreen::Pause}) {
        auto const frame{ui.draw(screen, {1280, 720})};
        ASSERT_FALSE(frame.triangles.empty());
        ASSERT_GT(frame.atlas_width, 0);
        ASSERT_GT(frame.atlas_height, 0);
        EXPECT_EQ(frame.atlas_rgba.size(),
                  static_cast<std::size_t>(frame.atlas_width) * frame.atlas_height * 4);
        EXPECT_TRUE(std::ranges::any_of(frame.triangles, [](host::MenuTriangle const& triangle) {
            return triangle[0].u != triangle[1].u || triangle[0].v != triangle[1].v;
        }));
    }
}

TEST(MenuUi, ClosingClearsPreviousFrame) {
    MenuUi ui;
    constexpr ScreenResolution size{1280, 720};
    ASSERT_FALSE(ui.draw(MenuScreen::Pause, size).triangles.empty());
    EXPECT_TRUE(ui.draw(MenuScreen::Closed, size).triangles.empty());
    EXPECT_TRUE(ui.draw(MenuScreen::Completion, size).triangles.empty());
}

TEST(MenuUi, WindowRemainsCenteredAfterResize) {
    MenuUi ui;
    for (auto const size :
         {ScreenResolution{1280, 720}, ScreenResolution{1920, 1080}, ScreenResolution{320, 180}}) {
        auto const frame{ui.draw(MenuScreen::Main, size)};
        ASSERT_FALSE(frame.triangles.empty());
        auto left{static_cast<float>(size.width)};
        auto top{static_cast<float>(size.height)};
        float right{};
        float bottom{};
        for (auto const& triangle : frame.triangles) {
            for (auto const& vertex : triangle) {
                left = std::min(left, vertex.x);
                top = std::min(top, vertex.y);
                right = std::max(right, vertex.x);
                bottom = std::max(bottom, vertex.y);
            }
        }
        EXPECT_NEAR((left + right) * 0.5f, size.width * 0.5f, 1.f);
        EXPECT_NEAR((top + bottom) * 0.5f, size.height * 0.5f, 1.f);
        EXPECT_NEAR(right - left, std::min(size.width, 400), 2.f);
        EXPECT_NEAR(bottom - top, std::min(size.height, 240), 2.f);
    }
    EXPECT_TRUE(ui.draw(MenuScreen::Main, {}).triangles.empty());
}
}
