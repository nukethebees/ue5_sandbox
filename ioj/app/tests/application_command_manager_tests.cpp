#include "app/application_command_manager.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/launch_request.h"
#include <ioj/input/logical/actions.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/player_settings.h>
#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <gtest/gtest.h>

#include <string>

namespace ioj::tests {

TEST(ApplicationErrors, FatalChecksPreserveDiagnosticHistory) {
    Strings strings;
    ApplicationErrors errors{strings};
    testing::internal::CaptureStderr();
    EXPECT_FALSE(errors.has_fatal());

    auto const warning{errors.warn(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_FALSE(errors.has_fatal());
    EXPECT_FALSE(errors.has_fatal());

    auto const fatal{errors.fatal(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_NE(warning, fatal);
    EXPECT_TRUE(errors.has_fatal());
    EXPECT_TRUE(errors.has_fatal());

    auto const brief{errors.warn(ApplicationErrorKind::SaveProfile, "Busy")};
    auto const latest{errors.warn(ApplicationErrorKind::SaveProfile, "Profile not saved")};
    EXPECT_TRUE(errors.has_fatal());
    EXPECT_TRUE(testing::internal::GetCapturedStderr().empty());

    for (int i = 0; i < 2; ++i) {
        testing::internal::CaptureStderr();
        errors.report();
        auto output{testing::internal::GetCapturedStderr()};
        std::erase(output, '\r');
        EXPECT_EQ(output, "Missing level\n[LoadLevel] Missing level\nBusy\nProfile not saved\n");
        EXPECT_TRUE(errors.has_fatal());
    }

    StringDecodeBuffer buffer;
    EXPECT_EQ(errors.message(warning, buffer), "Missing level");
    EXPECT_EQ(errors.message(fatal, buffer), "Missing level");
    EXPECT_EQ(errors.message(brief, buffer), "Busy");
    EXPECT_EQ(errors.message(latest, buffer), "Profile not saved");
}

TEST(ApplicationCommandManager, PreservesLaunchOrderAndPayloadsAcrossChildBoundaries) {
    ApplicationCommandManager commands;
    PlayerSettings const settings{};
    MainMenu menu;
    auto& draft{menu.settings_draft()};
    ASSERT_TRUE(draft.set_setting(GameSetting::MasterVolume, 0.4f));

    LaunchRequest const first{LevelHandle{3, 1}, {levels::launch::TimeScale{0.5}}};
    LaunchRequest const second{LevelHandle{7, 2}, {levels::launch::TimeScale{2.0}}};
    commands.navigate(MenuDestination::make_page(MainMenuItem::Audio));
    commands.synchronize_resize();
    commands.launch(first);
    commands.toggle_fullscreen();
    commands.launch(second);

    LaunchRequest request;
    auto const check_launch = [&](DispatchResult window, LaunchRequest const& expected) {
        auto const operation{commands.dispatch(
            DispatchContext::Menu, menu, settings, nullptr, nullptr, false, nullptr)};
        ASSERT_EQ(operation, window);
        EXPECT_EQ(menu.page(), MainMenuItem::Audio);
        EXPECT_EQ(draft.pending().audio.master_volume, 0.4f);

        auto const child{commands.dispatch(
            DispatchContext::Menu, menu, settings, nullptr, nullptr, false, nullptr)};
        ASSERT_EQ(child, DispatchResult::Leave);
        ASSERT_FALSE(commands.empty());

        auto const outside{commands.dispatch(
            DispatchContext::Outside, menu, settings, nullptr, nullptr, false, &request)};
        ASSERT_EQ(outside, DispatchResult::Launch);
        EXPECT_EQ(draft.pending().audio.master_volume, 0.4f);
        EXPECT_EQ(request.level_handle, expected.level_handle);
        EXPECT_EQ(request.options.requested_time_scale, expected.options.requested_time_scale);
    };
    check_launch(DispatchResult::SynchronizeResize, first);
    check_launch(DispatchResult::ToggleFullscreen, second);

    EXPECT_TRUE(commands.empty());
    auto const drained{commands.dispatch(
        DispatchContext::Outside, menu, settings, nullptr, nullptr, false, &request)};
    EXPECT_EQ(drained, DispatchResult::Continue);
}

}
