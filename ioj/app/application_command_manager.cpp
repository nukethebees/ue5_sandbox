#include "app/application_command_manager.h"

#include "app/application_command.h"
#include <ioj/input/logical/actions.h>
#include <ioj/require.h>

#include <cstdint>
#include <utility>

namespace ioj {
auto ApplicationCommandManager::empty() const noexcept -> bool {
    return commands_.empty();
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

auto ApplicationCommandManager::dispatch(DispatchContext context)
    -> DispatchResult {
    auto const consume = [&](std::uint32_t count, DispatchResult result) {
        commands_.remove_prefix(count);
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
            case LoopControl::Quit:
                break;
        }
        break;
    }

    return consume(i, i < commands_.size() ? DispatchResult::Leave : DispatchResult::Continue);
}
}
