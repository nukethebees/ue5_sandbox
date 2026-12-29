#pragma once

#include <ioj/bridge/level_frame.h>
#include <ioj/levels/launch_options.h>
#include <ioj/presentation/level_presentation_systems.h>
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
                levels::LaunchOptions const& launch_options,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : options{launch_options}
        , simulation{std::move(data), memory, tick_zero_end_result}
        , presentation{memory} {}

    void resume() {
        if (simulation.requested_state() == sim::LevelState::Paused) {
            simulation.resume();
            previous_frame = std::chrono::steady_clock::now();
        }
    }

    levels::LaunchOptions options;
    bridge::LevelFrameStorage frame_storage;
    sim::LevelSim simulation;
    presentation::LevelPresentationSystems presentation;
    std::chrono::steady_clock::time_point previous_frame{};
};
}
