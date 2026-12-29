#pragma once

#include "app/application_command.h"
#include "app/launch_request.h"
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/require.h>
#include <ioj/virtual_array.h>

#include <utility>

namespace ioj {
struct ApplicationQueue {
    void close_settings_prompt(MainMenu& menu, SettingsPromptResult result) {
        auto const destination{menu.dismiss_settings_prompt()};
        order.push_back(ApplicationCommand::make_close_settings_prompt(result));
        if (result != SettingsPromptResult::Stay &&
            destination.kind() != MenuDestinationKind::None) {
            order.push_back(ApplicationCommand::make_navigate(destination));
        }
    }

    void launch(LaunchRequest request) {
        auto const index{launches.size()};
        require(LaunchRequestIndex::is_valid_value(index),
                "Launch request index exceeds its packed field");

        launches.push_back(std::move(request));
        order.push_back(ApplicationCommand::make_launch(LaunchRequestIndex{index}));
    }

    void recover_to_main_menu(ErrorHandle error) {
        order.push_back(ApplicationCommand::make_recover_to_main_menu(error));
    }

    void finish_batch() {
        order.clear();
        launches.clear();
    }

    VirtualArray<ApplicationCommand> order;
    VirtualArray<LaunchRequest> launches;
};
}
