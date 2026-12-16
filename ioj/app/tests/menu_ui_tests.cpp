#include "app/application_queue.h"
#include "app/input/physical/physical_input_batch.h"
#include "app/menu_ui.h"
#include <ioj/menu/player_menu.h>
#include <ioj/settings/screen_resolution.h>

#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>

namespace ioj::tests {
namespace {
auto has_textured_triangle(ImDrawList const* list) -> bool {
    for (auto const& command : list->CmdBuffer) {
        auto const* vertices{list->VtxBuffer.Data + command.VtxOffset};
        auto const* indices{list->IdxBuffer.Data + command.IdxOffset};
        auto const count{command.ElemCount};
        for (unsigned i{}; i < count; i += 3) {
            auto const a{vertices[indices[i]].uv};
            auto const b{vertices[indices[i + 1]].uv};
            if (a.x != b.x || a.y != b.y) {
                return true;
            }
        }
    }
    return false;
}
}

TEST(MenuUi, MainAndPauseHaveTexturedGeometry) {
    MenuUi ui;
    PhysicalInputBatch const events;
    ApplicationQueue work;
    for (auto const screen : {MenuScreen::Main, MenuScreen::Pause}) {
        auto const* frame{ui.draw(screen, {1280, 720}, events, 1.f, work)};
        ASSERT_NE(frame, nullptr);
        ASSERT_GT(frame->TotalIdxCount, 0);
        ASSERT_NE(frame->Textures, nullptr);
        ASSERT_EQ(frame->Textures->Size, 1);
        auto const& atlas{*frame->Textures->front()};
        EXPECT_EQ(atlas.GetTexID(), 1u);
        EXPECT_GT(atlas.Width, 0);
        EXPECT_GT(atlas.Height, 0);
        EXPECT_NE(atlas.Pixels, nullptr);
        EXPECT_EQ(atlas.Format, ImTextureFormat_RGBA32);
        EXPECT_EQ(atlas.GetSizeInBytes(), atlas.Width * atlas.Height * 4);
        EXPECT_TRUE(std::ranges::any_of(frame->CmdLists, has_textured_triangle));
    }
}

TEST(MenuUi, ClosingClearsPreviousFrame) {
    MenuUi ui;
    PhysicalInputBatch const events;
    ApplicationQueue work;
    constexpr ScreenResolution size{1280, 720};
    ASSERT_NE(ui.draw(MenuScreen::Pause, size, events, 1.f, work), nullptr);
    EXPECT_EQ(ui.draw(MenuScreen::Closed, size, events, 1.f, work), nullptr);
    EXPECT_EQ(ui.draw(MenuScreen::Completion, size, events, 1.f, work), nullptr);
}

TEST(MenuUi, WindowLayoutsFollowViewportSize) {
    MenuUi ui;
    PhysicalInputBatch const events;
    ApplicationQueue work;
    auto const verify = [&](MenuScreen screen, ScreenResolution size, ScreenResolution expected) {
        auto const* frame{ui.draw(screen, size, events, 1.f, work)};
        ASSERT_NE(frame, nullptr);
        ASSERT_GT(frame->TotalIdxCount, 0);
        auto left{static_cast<float>(size.width)};
        auto top{static_cast<float>(size.height)};
        float right{};
        float bottom{};
        for (auto const* list : frame->CmdLists) {
            for (auto const& command : list->CmdBuffer) {
                auto const* vertices{list->VtxBuffer.Data + command.VtxOffset};
                auto const* indices{list->IdxBuffer.Data + command.IdxOffset};
                auto const count{command.ElemCount};
                auto const rect{command.ClipRect};
                for (unsigned i{}; i < count; ++i) {
                    auto const pos{vertices[indices[i]].pos};
                    auto const x{std::clamp(pos.x, rect.x, rect.z)};
                    auto const y{std::clamp(pos.y, rect.y, rect.w)};
                    left = std::min(left, x);
                    top = std::min(top, y);
                    right = std::max(right, x);
                    bottom = std::max(bottom, y);
                }
            }
        }
        EXPECT_NEAR((left + right) * 0.5, size.width * 0.5, 1.0);
        EXPECT_NEAR((top + bottom) * 0.5, size.height * 0.5, 1.0);
        EXPECT_NEAR(right - left, expected.width, 2.f);
        EXPECT_NEAR(bottom - top, expected.height, 2.f);
    };

    for (auto const size :
         {ScreenResolution{1280, 720}, ScreenResolution{1920, 1080}, ScreenResolution{320, 180}}) {
        verify(MenuScreen::Main, size, size);
        verify(MenuScreen::Pause, size, {std::min(size.width, 400), std::min(size.height, 240)});
    }
    EXPECT_EQ(ui.draw(MenuScreen::Main, {}, events, 1.f, work), nullptr);
}
}
