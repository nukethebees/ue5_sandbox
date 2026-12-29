#include "app/application_command_manager.h"
#include "app/application_errors.h"
#include "app/input/physical/physical_input_batch.h"
#include "app/launch_request.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/menu/main_menu.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/vector.h>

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
    MainMenu menu;
    MenuUi ui;
    PhysicalInputBatch const events;
    ApplicationCommandManager commands;
    for (auto const screen : {MenuScreen::Main, MenuScreen::Pause}) {
        menu.open(screen);
        auto const* frame{ui.draw(menu, {1280, 720}, events, 1.f, commands).draw_data};
        ASSERT_NE(frame, nullptr);
        ASSERT_GT(frame->TotalIdxCount, 0);
        EXPECT_TRUE(std::ranges::any_of(frame->CmdLists, has_textured_triangle));
    }
}

TEST(MenuUi, ButtonPressSignalsOnceAndReleaseQueuesNavigation) {
    MainMenu menu;
    menu.open(MenuScreen::Main);
    MenuUi ui;
    PhysicalInputBatch events;
    ApplicationCommandManager commands;
    ApplicationErrors errors;
    PlayerSettings const settings{};
    auto const draw = [&] {
        auto const frame{ui.draw(menu, {1280, 720}, events, 1.f, commands)};
        events.clear();
        return frame.event;
    };

    auto const click = [&](Vector2f position) {
        events.motion(position, {});
        EXPECT_EQ(draw(), MenuUiEvent::None);

        events.pointer_button(position, PhysicalKey::LeftMouseButton, ButtonState::Pressed, 1);
        EXPECT_EQ(draw(), MenuUiEvent::ButtonPressed);
        EXPECT_EQ(draw(), MenuUiEvent::None);
        EXPECT_TRUE(commands.empty());

        events.pointer_button(position, PhysicalKey::LeftMouseButton, ButtonState::Released, 1);
        EXPECT_EQ(draw(), MenuUiEvent::None);
    };

    auto const finish_transition = [&](MainMenuItem destination) {
        LaunchRequest request;
        auto const outside{commands.dispatch(DispatchContext::Outside,
                                             menu,
                                             settings,
                                             errors,
                                             RunMode::Play,
                                             nullptr,
                                             false,
                                             &request)};
        ASSERT_TRUE(outside);
        EXPECT_EQ(*outside, DispatchResult::Continue);
        EXPECT_EQ(menu.page(), destination);
        EXPECT_TRUE(commands.empty());
    };

    Vector2f const level_editor{60.f, 39.f};
    click(level_editor);
    auto const entry{commands.dispatch(
        DispatchContext::Menu, menu, settings, errors, RunMode::Play, nullptr, false, nullptr)};
    ASSERT_TRUE(entry);
    ASSERT_EQ(*entry, DispatchResult::Leave);
    EXPECT_EQ(menu.page(), MainMenuItem::SelectLevel);
    EXPECT_FALSE(commands.empty());
    finish_transition(MainMenuItem::LevelEditor);

    click(level_editor);
    EXPECT_TRUE(commands.empty());

    Vector2f const select_level{60.f, 16.f};
    click(select_level);
    auto const departure{commands.dispatch(
        DispatchContext::Editor, menu, settings, errors, RunMode::Play, nullptr, false, nullptr)};
    ASSERT_TRUE(departure);
    ASSERT_EQ(*departure, DispatchResult::Leave);
    EXPECT_EQ(menu.page(), MainMenuItem::LevelEditor);
    EXPECT_FALSE(commands.empty());
    finish_transition(MainMenuItem::SelectLevel);
}

TEST(MenuUi, ClosingClearsPreviousFrame) {
    MainMenu menu;
    MenuUi ui;
    PhysicalInputBatch const events;
    ApplicationCommandManager commands;
    constexpr ScreenResolution size{1280, 720};
    menu.open(MenuScreen::Pause);
    ASSERT_NE(ui.draw(menu, size, events, 1.f, commands).draw_data, nullptr);
    menu.open(MenuScreen::Closed);
    EXPECT_EQ(ui.draw(menu, size, events, 1.f, commands).draw_data, nullptr);
    menu.open(MenuScreen::Completion);
    EXPECT_EQ(ui.draw(menu, size, events, 1.f, commands).draw_data, nullptr);
}
}
