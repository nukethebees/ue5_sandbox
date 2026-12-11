#pragma once

#include "player/available_level.h"
#include "player/launch_request.h"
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
#include <utility>

namespace ioj {
struct ActiveLevel {
    ActiveLevel(memory::BumpResource& arena,
                LaunchRequest&& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : scope{arena}
        , source{std::move(launch.level)}
        , options{std::move(launch.options)}
        , simulation{std::move(data), arena, &tick_zero_end_result}
        , presentation{arena} {
        if (options.presentation_mode == levels::PresentationMode::Visual) {
            presentation.explosions.initialize(source.definition.settings().presentation,
                                               simulation.clock().tick_period());
        }
    }

    auto control_context() const -> levels::ControlContext {
        return options.presentation_mode == levels::PresentationMode::SimulationOnly
                 ? levels::ControlContext::Benchmark
                 : options.control_context;
    }

    void prepare_explosions(presentation::LevelFrame& frame) {
        if (options.presentation_mode == levels::PresentationMode::Visual) {
            frame.explosions = presentation.explosions.update(
                simulation.clock().get_completed_ticks(), frame.events);
        }
    }

    void resume() {
        if (simulation.requested_state() == sim::LevelState::Paused) {
            simulation.resume();
            previous_frame = std::chrono::steady_clock::now();
        }
    }

    memory::BumpResourceScope scope;
    AvailableLevel source;
    levels::LaunchOptions options;
    sim::LevelSim simulation;
    presentation::LevelPresentationSystems presentation;
    std::chrono::steady_clock::time_point previous_frame{};
};
}
