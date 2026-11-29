#include "player/level_controls.h"

#include <ioj/sim/levels/level_sim.h>

namespace ioj {
auto LevelControls::input_context() const -> InputContext {
    switch (context) {
        case levels::ControlContext::Observer:
            return InputContext::Observer;
        case levels::ControlContext::Benchmark:
            return InputContext::Benchmark;
        case levels::ControlContext::Player: {
            auto const* ship{simulation.player_ship_simulation()};
            if (ship && ship->is_alive(simulation.entity_tables().health)) {
                return InputContext::Gameplay;
            }
            break;
        }
        case levels::ControlContext::None:
            break;
    }
    return InputContext::Menu;
}
void LevelControls::set_simulation_mode(levels::LaunchMode mode) {
    auto const state{simulation.requested_state()};
    if (mode == levels::LaunchMode::Paused && state == sim::LevelState::Running) {
        simulation.pause();
    } else if (mode == levels::LaunchMode::Running && state == sim::LevelState::Paused) {
        simulation.resume();
        previous_frame = std::chrono::steady_clock::now();
    }
}
}
