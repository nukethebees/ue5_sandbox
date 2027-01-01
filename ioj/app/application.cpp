#include "app/application.h"

#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/game_paths.h"
#include "app/window.h"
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
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/window_position.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/levels/simulation_frame_events.h>
#include <ioj/sim/time/sim_clock.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <chrono>
#include <expected>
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

auto Application::create(CliArgs const& args,
                         GamePaths const& paths,
                         s7::S7Sources& sources,
                         ApplicationErrors& errors) noexcept
    -> std::expected<Application, ErrorHandle> {
    if (args.launch_display_mode == LaunchDisplayMode::Headless) {
        return std::expected<Application, ErrorHandle>{std::in_place};
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }

    auto requested_mode{args.launch_display_mode};
    if (!requested_mode && args.initial_window_position != WindowPosition{}) {
        requested_mode = LaunchDisplayMode::Windowed;
    }

    auto window{Window::create()};
    auto const desktop{window.desktop_resolution()};

    PlayerSettings settings;
    settings.load(sources,
                  sources.files().path(paths.scripts_directory),
                  paths.preferences_path,
                  desktop,
                  requested_mode);

    if (auto display{
            initial_display(requested_mode, args.initial_window_size, settings.display())}) {
        if (display->mode == GameWindowMode::Windowed &&
            args.initial_window_position != WindowPosition{}) {
            window.set_position(args.initial_window_position);
        }

        settings.set_running_display(window.configure(*display));
    }

    return std::expected<Application, ErrorHandle>{
        std::in_place, std::move(window), std::move(settings)};
}

auto Application::dispatch_commands() noexcept -> DispatchResult {
    auto const cmds{commands_.remaining_commands()};
    std::uint32_t i{0};

    for (auto const cmd : cmds) {
        switch (cmd.kind()) {
            case ApplicationCommandKind::ToggleFullscreen:
                ++i;
                break;
            case ApplicationCommandKind::SynchronizeResize:
                ++i;
                break;
            case ApplicationCommandKind::Quit:
                ++i;
                commands_.consume(i);
                return DispatchResult::Quit;
        }
        break;
    }

    commands_.consume(i);
    return DispatchResult::Continue;
}

void Application::run(CliArgs const& args, levels::LevelDefinition const& definition) noexcept {
    auto const cmd{dispatch_commands()};

    switch (cmd) {
        case DispatchResult::Quit:
            return;
        default:
            break;
    }

    run_level(args, definition);
}

void Application::run_level(CliArgs const& args,
                            levels::LevelDefinition const& definition) noexcept {
    if (presentation_) {
        presentation_->window.show(presentation_->settings);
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

    if (presentation_) {
        presentation_->input.set_camera_lock(benchmark);
        presentation_->systems.initialize(
            definition,
            options,
            simulation,
            initial_observer_speed(presentation_->settings.application().observer));
    }

    if (benchmark || !presentation_ || !presentation_->settings.application().start_levels_paused) {
        simulation.start();
    }

    if (presentation_) {
        auto previous_input{std::chrono::steady_clock::now()};
        auto previous_frame{previous_input};

        while (!result) {
            IOJ_PROFILE_SCOPE("Application::run::frame");

            if (dispatch_commands() == DispatchResult::Quit) {
                break;
            }

            if (!presentation_->process_input(
                    capped_elapsed_seconds(previous_input), simulation, options.control_context)) {
                result = simulation.stop_run(sim::RunOutcome::make_quit());
                return;
            }

            auto const seconds{capped_elapsed_seconds(previous_frame)};
            result = simulation.advance(seconds);

            auto const visual_seconds{simulation.state() == sim::LevelState::Running ||
                                              !simulation.frame_events().ticks.empty()
                                          ? seconds
                                          : 0.0};
            presentation_->systems.update(simulation, visual_seconds);
        }
    } else {
        auto const seconds{simulation.clock().tick_period()};
        while (!result) {
            IOJ_PROFILE_SCOPE("Application::run::frame");

            if (dispatch_commands() == DispatchResult::Quit) {
                break;
            }

            result = simulation.advance(seconds);
        }
    }
}

auto Presentation::process_input(double seconds,
                                 sim::LevelSim& simulation,
                                 levels::ControlContext context) noexcept -> bool {
    IOJ_PROFILE_SCOPE("Presentation::process_input");
    auto& sdl_window{*window.sdl_window()};
    auto const events{input.poll(sdl_window, devices)};
    if (events.close_requested() || level_abort_requested(sdl_window, devices)) {
        return false;
    }

    if (events.viewport_changed()) {
        window.synchronize_resize(settings);
    }

    auto const route{input_context(simulation, context)};
    auto const& controls{settings.applied().controls};
    input.synchronize(sdl_window, devices, route, controls);
    input.map_pending_events(devices, controls);
    for (auto action : input.commands()) {
        using enum host::PlayerAction;
        switch (action) {
            case ToggleFullscreen:
                window.toggle_fullscreen();
                window.synchronize_resize(settings);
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
                input.toggle_camera_lock();
                break;
        }
    }

    if (route == InputContext::Observer) {
        systems.advance_camera(input.observer_input(), seconds);
    } else if (route == InputContext::Gameplay) {
        simulation.append_player_input(input.ship_input());
    }

    return true;
}
}
