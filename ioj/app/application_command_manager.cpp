#include "app/application_command_manager.h"

#include "app/active_level.h"
#include "app/application_command.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/launch_request.h"
#include "app/run_mode.h"
#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/require.h>
#include <ioj/settings/player_settings.h>

#include <cstdint>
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

void ApplicationCommandManager::toggle_fullscreen() {
    commands_.push_back(ApplicationCommand::make_toggle_fullscreen());
}

void ApplicationCommandManager::synchronize_resize() {
    commands_.push_back(ApplicationCommand::make_synchronize_resize());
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

auto ApplicationCommandManager::dispatch(DispatchContext context,
                                         MainMenu& menu,
                                         PlayerSettings const& settings,
                                         ApplicationErrors& errors,
                                         RunMode mode,
                                         ActiveLevel* level,
                                         bool presenting,
                                         LaunchRequest* request) -> DispatchResult {
    auto const benchmark{context != DispatchContext::Menu && mode == RunMode::Benchmark};
    auto const consume = [&](std::uint32_t count, DispatchResult result) {
        commands_.remove_prefix(count);
        if (commands_.empty()) {
            launches_.clear();
        }
        return result;
    };

    std::uint32_t i{};
    for (; i < commands_.size(); ++i) {
        auto const command{commands_[i]};
        if (context == DispatchContext::Editor && command.kind() != LoopControl::ToggleFullscreen &&
            command.kind() != LoopControl::SynchronizeResize) {
            break;
        }

        // Continue consumes the command. Break leaves it for the session.
        switch (command.kind()) {
            case LoopControl::ToggleFullscreen:
                return consume(i + 1, DispatchResult::ToggleFullscreen);
            case LoopControl::SynchronizeResize:
                return consume(i + 1, DispatchResult::SynchronizeResize);
            case LoopControl::Navigate: {
                auto const destination{command.navigate()};
                if (context == DispatchContext::Menu && menu.screen() == MenuScreen::Main &&
                    destination == MenuDestination::make_page(MainMenuItem::LevelEditor)) {
                    break;
                }

                dispatch_navigation(destination, menu, settings, level, presenting);
                continue;
            }
            case LoopControl::CloseSettingsPrompt:
                if (menu.transaction() == SettingsTransaction::Closing) {
                    menu.close_settings_prompt(command.close_settings_prompt());
                }
                continue;
            case LoopControl::Launch:
                if (context == DispatchContext::Benchmark) {
                    continue;
                }
                if (context == DispatchContext::Outside) {
                    *request = std::move(launches_[command.launch().value()]);
                    return consume(i + 1, DispatchResult::Launch);
                }
                break;
            case LoopControl::ReturnToMainMenu:
                if (benchmark) {
                    errors.fatal(ApplicationErrorKind::BenchmarkCancelled,
                                 "Benchmark cancelled by ReturnToMainMenu");
                    return consume(i + 1, DispatchResult::Leave);
                }
                if (context == DispatchContext::Outside) {
                    menu.open(MenuScreen::Main);
                    continue;
                }
                if (context == DispatchContext::Game) {
                    menu.remember_level(level->simulation.level_metadata().id.value);
                }
                break;
            case LoopControl::Quit:
                if (benchmark) {
                    errors.fatal(ApplicationErrorKind::BenchmarkCancelled,
                                 "Benchmark cancelled by Quit");
                    return consume(i + 1, DispatchResult::Leave);
                }
                break;
        }
        break;
    }

    return consume(i, i < commands_.size() ? DispatchResult::Leave : DispatchResult::Continue);
}

void ApplicationCommandManager::dispatch_navigation(MenuDestination destination,
                                                    MainMenu& menu,
                                                    PlayerSettings const& settings,
                                                    ActiveLevel* level,
                                                    bool presenting) {
    switch (destination.kind()) {
        case MenuDestinationKind::None:
            return;
        case MenuDestinationKind::Page:
            if (menu.screen() == MenuScreen::Main) {
                auto const page{destination.page()};
                if (page == MainMenuItem::Quit) {
                    quit();
                } else {
                    menu.select_page(page);
                }
            }
            return;
        case MenuDestinationKind::PauseItem:
            if (menu.screen() != MenuScreen::Pause) {
                return;
            }
            break;
    }

    using enum host::PauseMenuItem;
    auto const item{destination.pause_item()};
    switch (item) {
        case Resume:
            if (level && presenting) {
                level->resume();
                menu.open(MenuScreen::Closed);
            }
            return;
        case Controls:
        case Audio:
            menu.select_page(item == Audio ? MainMenuItem::Audio : MainMenuItem::Controls);
            menu.select(menu.primary_target(settings.view()));
            return;
        case LevelSelect:
            return_to_main_menu();
            return;
        case Quit:
            quit();
            return;
    }
}
}
