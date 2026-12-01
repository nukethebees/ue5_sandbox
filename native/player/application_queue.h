#pragma once

#include "player/application_work.h"
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/require.h>

#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

namespace ioj {
struct AvailableLevel {
    levels::LevelDefinition definition;
    std::filesystem::path source_path;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct LaunchRequest {
    AvailableLevel level;
    levels::LaunchOptions options;
    bool direct{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct ApplicationQueue {
    void close_settings_prompt(PlayerMenu& menu, SettingsPromptResult result) {
        auto const destination{menu.dismiss_settings_prompt()};
        order.push_back(ApplicationWork::make_close_settings_prompt(result));
        if (result != SettingsPromptResult::Stay &&
            destination.kind() != MenuDestinationKind::None) {
            order.push_back(ApplicationWork::make_navigate(destination));
        }
    }

    void launch(LaunchRequest request) {
        auto const index{launches.size()};
        require(index <= LaunchRequestIndex::value_layout.value_mask,
                "Launch request index exceeds its packed field");

        launches.push_back(std::move(request));
        order.push_back(
            ApplicationWork::make_launch(LaunchRequestIndex{static_cast<std::uint32_t>(index)}));
    }

    void recover_to_main_menu(ErrorHandle error) {
        order.push_back(ApplicationWork::make_recover_to_main_menu(error));
    }

    void clear() {
        order.clear();
        launches.clear();
    }

    std::vector<ApplicationWork> order;
    std::vector<LaunchRequest> launches;
};
}
