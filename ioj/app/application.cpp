#include "app/application.h"

#include "app/cli_args.h"
#include "app/window.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/constrained_numbers.h>
#include <ioj/duration.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_system.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/observer_speed.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/time/sim_clock.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <utility>

namespace ioj {
namespace {
auto capped_elapsed_seconds(std::chrono::steady_clock::time_point& previous) -> double {
    auto const now{std::chrono::steady_clock::now()};
    return std::min(0.1, std::chrono::duration<double>{now - std::exchange(previous, now)}.count());
}

auto input_context(sim::LevelSim const& simulation, levels::ControlContext context)
    -> InputContext {
    if (context == levels::ControlContext::Observer) {
        return InputContext::Observer;
    }

    if (context == levels::ControlContext::Player) {
        auto const* ship{simulation.player_ship_simulation()};
        if (ship && ship->is_alive(simulation.entity_tables())) {
            return InputContext::Gameplay;
        }
    }

    return InputContext::Inactive;
}
}

Application::Application(Window window, PlayerSettings settings)
    : window_{std::move(window)}
    , settings_{std::move(settings)}
    , devices_{*window_.sdl_window()}
    , input_{settings_.applied().controls, settings_.application().observer} {}

void Application::run(CliArgs const& args, levels::LevelDefinition const& definition) {
    if (args.launch_display_mode != LaunchDisplayMode::Headless) {
        window_.show(settings_);
    }

    auto const benchmark{args.command == CliCommand::Benchmark};
    levels::LaunchOptions options;
    if (args.command == CliCommand::Observe) {
        options.observer_camera = args.observe.camera;
    } else if (benchmark && !definition.camera()) {
        options.observer_camera = levels::ObserverCameraPose{};
    }

    if (options.observer_camera || definition.camera()) {
        options.control_context = levels::ControlContext::Observer;
    }

    if (benchmark) {
        options.requested_time_scale = levels::launch::TimeScale::make(args.benchmark.game_speed);
    }

    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
    };
    auto built{sim::make_level_simulation_init_data(definition, sim::LevelSimInitData{}, timing)};
    std::optional<sim::LevelResult> result;
    sim::LevelSim simulation{std::move(built), result};
    if (result) {
        return;
    }

    if (benchmark) {
        auto const ticks{levels::compile_timer_duration(
            Duration::make(args.benchmark.simulated_seconds), simulation.clock().tick_rate())};
        simulation.queue_level_end(ticks);
    }

    input_.set_camera_lock(benchmark);
    presentation::LevelPresentationSystems presentation;
    {
        auto frame{bridge::level_frame(simulation)};
        presentation.initialize(definition,
                                options,
                                simulation.clock(),
                                initial_observer_speed(settings_.application().observer),
                                frame);
    }

    if (benchmark || !settings_.application().start_levels_paused) {
        simulation.start();
    }

    auto previous_input{std::chrono::steady_clock::now()};
    auto previous_frame{previous_input};
    while (!result) {
        IOJ_PROFILE_SCOPE("Application::run::frame");
        if (!process_input(capped_elapsed_seconds(previous_input),
                           simulation,
                           presentation,
                           options.control_context)) {
            result = simulation.stop_run(sim::RunOutcome::make_quit());
            return;
        }

        auto const seconds{capped_elapsed_seconds(previous_frame)};
        result = simulation.advance(seconds);
        auto frame{bridge::level_frame(simulation)};
        auto const visual_seconds{
            simulation.state() == sim::LevelState::Running || !frame.events.ticks.empty() ? seconds
                                                                                          : 0.0};
        presentation.update(simulation.clock(), visual_seconds, frame);
    }
}

auto Application::process_input(double seconds,
                                sim::LevelSim& simulation,
                                presentation::LevelPresentationSystems& presentation,
                                levels::ControlContext context) -> bool {
    IOJ_PROFILE_SCOPE("Application::process_input");
    auto const window{input_.poll(devices_)};
    if (window.close_requested() || level_abort_requested(devices_)) {
        return false;
    }

    if (window.viewport_changed()) {
        window_.synchronize_resize(settings_);
    }

    auto const route{input_context(simulation, context)};
    input_.synchronize(devices_, route);
    input_.map_pending_events(devices_);
    for (auto action : input_.commands()) {
        using enum host::PlayerAction;
        switch (action) {
            case ToggleFullscreen:
                if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
                    window_.toggle_fullscreen();
                    window_.synchronize_resize(settings_);
                }
                break;
            case ToggleSimulationPause:
                switch (simulation.requested_state()) {
                    case sim::LevelState::Running:
                        simulation.pause();
                        break;
                    case sim::LevelState::Paused:
                        simulation.resume();
                        break;
                    case sim::LevelState::Uninitialised:
                    case sim::LevelState::Stopped:
                        break;
                }
                break;
            case ToggleCameraLock:
                input_.toggle_camera_lock();
                break;
        }
    }

    if (route == InputContext::Observer) {
        presentation.advance_camera(input_.observer_input(), seconds);
    } else if (route == InputContext::Gameplay) {
        simulation.append_player_input(input_.ship_input());
    }

    return true;
}
}
