#pragma once

#include "app/launch_request.h"
#include <ioj/levels/launch_options.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>

#include <chrono>
#include <memory_resource>
#include <optional>
#include <utility>

namespace ioj {
struct ActiveLevel {
    ActiveLevel(std::pmr::memory_resource& memory,
                LaunchRequest const& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : options{launch.options}
        , simulation{std::move(data), memory, tick_zero_end_result} {}

    void resume() {
        if (simulation.requested_state() == sim::LevelState::Paused) {
            simulation.resume();
            previous_frame = std::chrono::steady_clock::now();
        }
    }

    levels::LaunchOptions options;
    sim::LevelSim simulation;
    std::chrono::steady_clock::time_point previous_frame{std::chrono::steady_clock::now()};
};
}
