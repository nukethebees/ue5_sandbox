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
#include <expected>
#include <print>
#include <string_view>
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

auto ApplicationCommandManager::dispatch_menu(MainMenu& menu,
                                              PlayerSettings const& settings,
                                              ApplicationErrors& errors,
                                              RunMode mode)
    -> std::expected<DispatchResult, ErrorHandle> {
    return dispatch(
        DispatchContext::Menu, menu, settings, errors, mode, nullptr, false, {}, nullptr);
}

auto ApplicationCommandManager::dispatch_editor(MainMenu& menu,
                                                PlayerSettings const& settings,
                                                ApplicationErrors& errors,
                                                RunMode mode)
    -> std::expected<DispatchResult, ErrorHandle> {
    return dispatch(
        DispatchContext::Editor, menu, settings, errors, mode, nullptr, false, {}, nullptr);
}

auto ApplicationCommandManager::dispatch_game(MainMenu& menu,
                                              PlayerSettings const& settings,
                                              ApplicationErrors& errors,
                                              RunMode mode,
                                              ActiveLevel& level,
                                              bool presenting,
                                              std::string_view source_path)
    -> std::expected<DispatchResult, ErrorHandle> {
    return dispatch(DispatchContext::Game,
                    menu,
                    settings,
                    errors,
                    mode,
                    &level,
                    presenting,
                    source_path,
                    nullptr);
}

auto ApplicationCommandManager::dispatch_benchmark(MainMenu& menu,
                                                   PlayerSettings const& settings,
                                                   ApplicationErrors& errors,
                                                   ActiveLevel& level,
                                                   bool presenting)
    -> std::expected<DispatchResult, ErrorHandle> {
    return dispatch(DispatchContext::Benchmark,
                    menu,
                    settings,
                    errors,
                    RunMode::Benchmark,
                    &level,
                    presenting,
                    {},
                    nullptr);
}

auto ApplicationCommandManager::dispatch_after_leaving_child(MainMenu& menu,
                                                             PlayerSettings const& settings,
                                                             ApplicationErrors& errors,
                                                             RunMode mode,
                                                             LaunchRequest& request)
    -> std::expected<DispatchResult, ErrorHandle> {
    return dispatch(
        DispatchContext::Outside, menu, settings, errors, mode, nullptr, false, {}, &request);
}

auto ApplicationCommandManager::dispatch(DispatchContext context,
                                         MainMenu& menu,
                                         PlayerSettings const& settings,
                                         ApplicationErrors& errors,
                                         RunMode mode,
                                         ActiveLevel* level,
                                         bool presenting,
                                         std::string_view source_path,
                                         LaunchRequest* request)
    -> std::expected<DispatchResult, ErrorHandle> {
    auto const probe{context != DispatchContext::Menu &&
                     (mode == RunMode::ExitWhenReady || mode == RunMode::Benchmark)};
    std::uint32_t i{};
    for (; i < commands_.size(); ++i) {
        if (context == DispatchContext::Editor) {
            break;
        }

        // Continue consumes the command. Break leaves it for the session.
        auto const command{commands_[i]};
        switch (command.kind()) {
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
                    commands_.remove_prefix(i + 1);
                    if (commands_.empty()) {
                        launches_.clear();
                    }
                    return DispatchResult::Launch;
                }
                break;
            case LoopControl::ReturnToMainMenu:
                if (probe) {
                    return std::unexpected{errors.add(ApplicationError::AwaitReadiness,
                                                      "Level startup was cancelled")};
                }
                if (context == DispatchContext::Outside) {
                    menu.open(MenuScreen::Main);
                    continue;
                }
                if (context == DispatchContext::Game) {
                    menu.remember_level(level->simulation.level_metadata().id.value);
                }
                break;
            case LoopControl::RecoverToMainMenu:
                if (probe || context == DispatchContext::Outside) {
                    return std::unexpected{command.recover_to_main_menu()};
                }
                if (context == DispatchContext::Game) {
                    menu.remember_level(level->simulation.level_metadata().id.value);
                }
                break;
            case LoopControl::Quit:
                if (probe) {
                    return std::unexpected{errors.add(ApplicationError::AwaitReadiness,
                                                      "Engine exited before readiness")};
                }
                if (context == DispatchContext::Outside) {
                    return DispatchResult::Leave;
                }
                break;
            case LoopControl::Ready:
                if (context == DispatchContext::Benchmark) {
                    continue;
                }
                if (context == DispatchContext::Outside) {
                    return DispatchResult::Leave;
                }
                if (context == DispatchContext::Game) {
                    std::println("Ready: {}", source_path);
                }
                break;
        }
        break;
    }

    if (i < commands_.size()) {
        commands_.remove_prefix(i);
        return DispatchResult::Leave;
    }

    commands_.clear();
    launches_.clear();
    return DispatchResult::Continue;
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
