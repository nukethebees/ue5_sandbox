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

auto ApplicationCommandManager::dispatch() -> DispatchResult {
    while (idx_ < commands_.size()) {
        auto const cmd{commands_[idx_]};

        switch (cmd.kind()) {
            case ApplicationCommandKind::ToggleFullscreen:
                ++idx_;
                break;
            case ApplicationCommandKind::SynchronizeResize:
                ++idx_;
                break;
            case ApplicationCommandKind::Quit:
                ++idx_;
                return DispatchResult::Quit;
                break;
        }
        break;
    }

    return DispatchResult::Continue;
}
}
