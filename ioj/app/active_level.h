#pragma once

#include "app/application_work.h"
#include "app/launch_request.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/presentation_mode.h>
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
                LaunchRequest const& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : level_handle{launch.level_handle}
        , options{launch.options}
        , frame_storage{data.entity_limits}
        , simulation{std::move(data), memory, tick_zero_end_result}
        , presentation{memory} {}

    auto control_context() const -> levels::ControlContext {
        return options.presentation_mode == levels::PresentationMode::SimulationOnly
                 ? levels::ControlContext::Benchmark
                 : options.control_context;
    }

    void resume() {
        if (simulation.requested_state() == sim::LevelState::Paused) {
            simulation.resume();
            previous_frame = std::chrono::steady_clock::now();
        }
    }

    LevelHandle level_handle;
    levels::LaunchOptions options;
    bridge::LevelFrameStorage frame_storage;
    sim::LevelSim simulation;
    presentation::LevelPresentationSystems presentation;
    std::chrono::steady_clock::time_point previous_frame{};
};
}
