#pragma once

#include "app/application_work.h"
#include "app/launch_request.h"
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/require.h>

#include <cstdint>
#include <memory_resource>
#include <utility>
#include <vector>

namespace ioj {
struct ApplicationQueue {
    explicit ApplicationQueue(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : order{&memory}
        , launches{&memory} {}

    void close_settings_prompt(MainMenu& menu, SettingsPromptResult result) {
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

    void finish_batch() {
        order.clear();
        launches.clear();
    }

    std::pmr::vector<ApplicationWork> order;
    std::pmr::vector<LaunchRequest> launches;
};
}
