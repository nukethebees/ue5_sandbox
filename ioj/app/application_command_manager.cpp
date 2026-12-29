#include "app/application_command_manager.h"

#include <ioj/menu/main_menu.h>
#include <ioj/require.h>

#include <utility>

namespace ioj {
auto ApplicationCommandManager::empty() const noexcept -> bool {
    return commands_.empty();
}

void ApplicationCommandManager::launch(LaunchRequest request) {
    auto const index{launches_.size()};
    require(LaunchRequestIndex::is_valid_value(index),
            "Launch request index exceeds its packed field");

    launches_.push_back(std::move(request));
    commands_.push_back(ApplicationCommand::make_launch(LaunchRequestIndex{index}));
}

void ApplicationCommandManager::return_to_main_menu() {
    commands_.push_back(ApplicationCommand::make_return_to_main_menu());
}

void ApplicationCommandManager::quit() {
    commands_.push_back(ApplicationCommand::make_quit());
}

void ApplicationCommandManager::ready() {
    commands_.push_back(ApplicationCommand::make_ready());
}

void ApplicationCommandManager::recover_to_main_menu(ErrorHandle error) {
    commands_.push_back(ApplicationCommand::make_recover_to_main_menu(error));
}

void ApplicationCommandManager::navigate(MenuDestination destination) {
    commands_.push_back(ApplicationCommand::make_navigate(destination));
}

void ApplicationCommandManager::close_settings_prompt(MainMenu& menu, SettingsPromptResult result) {
    auto const destination{menu.dismiss_settings_prompt()};
    commands_.push_back(ApplicationCommand::make_close_settings_prompt(result));

    if (result != SettingsPromptResult::Stay && destination.kind() != MenuDestinationKind::None) {
        navigate(destination);
    }
}
}
