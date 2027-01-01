#include "app/application_command_manager.h"

#include "app/application_command.h"
#include "app/launch_request.h"
#include <ioj/input/logical/actions.h>
#include <ioj/require.h>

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

void ApplicationCommandManager::navigate(MainMenuItem page) {
    commands_.push_back(ApplicationCommand::make_navigate(page));
}

auto ApplicationCommandManager::dispatch(DispatchContext context,
                                         MenuScreen& screen,
                                         MainMenuItem& page,
                                         LaunchRequest* request) -> DispatchResult {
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
                if (screen == MenuScreen::Main) {
                    auto const next{command.navigate()};
                    if (context == DispatchContext::Menu && next == MainMenuItem::LevelEditor) {
                        break;
                    }

                    page = next;
                }
                continue;
            }
            case LoopControl::Launch:
                if (context == DispatchContext::Outside) {
                    *request = std::move(launches_[command.launch().value()]);
                    return consume(i + 1, DispatchResult::Launch);
                }
                break;
            case LoopControl::ReturnToMainMenu:
                if (context == DispatchContext::Outside) {
                    screen = MenuScreen::Main;
                    page = MainMenuItem::SelectLevel;
                    continue;
                }
                break;
            case LoopControl::Quit:
                break;
        }
        break;
    }

    return consume(i, i < commands_.size() ? DispatchResult::Leave : DispatchResult::Continue);
}
}
