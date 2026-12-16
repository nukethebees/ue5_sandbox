#pragma once

#include "app/application_work.h"
#include "app/launch_request.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>

#include <chrono>
#include <optional>
#include <string>
#include <utility>

namespace ioj {
struct ActiveLevel {
    ActiveLevel(memory::BumpResource& arena,
                LaunchRequest const& launch,
                std::string path,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : scope{arena}
        , level_handle{launch.level_handle}
        , options{launch.options}
        , source_path{std::move(path)}
        , simulation{std::move(data), arena, tick_zero_end_result}
        , presentation{arena} {}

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

    memory::BumpResourceScope scope;
    LevelHandle level_handle;
    levels::LaunchOptions options;
    std::string source_path;
    sim::LevelSim simulation;
    presentation::LevelPresentationSystems presentation;
    bridge::LevelFrameStorage frame_storage;
    std::chrono::steady_clock::time_point previous_frame{};
};
}
