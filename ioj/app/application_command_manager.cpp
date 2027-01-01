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

void ApplicationCommandManager::quit() noexcept {
    commands_.push_back(ApplicationCommand::make_quit());
}

void ApplicationCommandManager::toggle_fullscreen() noexcept {
    commands_.push_back(ApplicationCommand::make_toggle_fullscreen());
}

void ApplicationCommandManager::synchronize_resize() noexcept {
    commands_.push_back(ApplicationCommand::make_synchronize_resize());
}

void ApplicationCommandManager::add_command(LaunchRequest request) noexcept {
    commands_.push_back(ApplicationCommand::make_launch_level(launch_requests_.size()));
    launch_requests_.push_back(request);
}
}
