#include "app/application.h"

#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/launch_request.h"
#include "app/level_editor.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/duration.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_command.h>
#include <ioj/input/input_system.h>
#include <ioj/input/observer_speed.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/profiling/scope.h>
#include <ioj/require.h>
#include <ioj/s7/sources.h>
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
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <utility>

namespace ioj {
namespace {
void capture_exceptions(ApplicationErrors& errors, auto operation) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        operation();
    } catch (std::exception const& error) {
        errors.fatal(ApplicationErrorKind::UnexpectedException, error.what());
    } catch (...) {
        errors.fatal(ApplicationErrorKind::UnexpectedException,
                     "Unexpected exception while running the game");
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

auto capped_elapsed_seconds(std::chrono::steady_clock::time_point& previous) -> double {
    auto const now{std::chrono::steady_clock::now()};
    return std::min(0.1, std::chrono::duration<double>{now - std::exchange(previous, now)}.count());
}
}

/* **************************************** */
// Process lifecycle
/* **************************************** */
Application::Application(ApplicationErrors& errors,
                         Window window,
                         s7::S7Sources sources,
                         PlayerSettings settings,
                         RunMode run_mode)
    : errors_{errors}
    , window_{std::move(window)}
    , sources_{std::move(sources)}
    , settings_{std::move(settings)}
    , devices_{*window_.sdl_window()}
    , input_{settings_.applied().controls, settings_.application().observer}
    , run_mode_{run_mode} {}

void Application::run(CliArgs const& args, Strings& strings) {
    if (run_mode_ == RunMode::Play &&
        settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        audio_.initialize();
    }

    capture_exceptions(errors_, [&] { run_application_session(args, strings); });
}

/* **************************************** */
// Game loop
/* **************************************** */
void Application::run_application_session(CliArgs const& args, Strings& strings) {
    auto previous_input{std::chrono::steady_clock::now()};
    screen_ = args.command == CliCommand::MainMenu ? MenuScreen::Main : MenuScreen::Closed;
    start_presentation();

    if (args.command != CliCommand::MainMenu) {
        queue_direct_launch(args, strings);
        if (errors_.has_fatal()) {
            return;
        }
    }

    for (;;) {
        LaunchRequest request{};
        auto const dispatch{dispatch_commands(DispatchContext::Outside, &request)};
        if (errors_.has_fatal()) {
            return;
        }

        switch (dispatch) {
            case DispatchResult::Leave:
                return;
            case DispatchResult::Launch: {
                run_level_session(std::move(request), previous_input);
                if (errors_.has_fatal() || run_mode_ == RunMode::Benchmark) {
                    return;
                }
                continue;
            }
            default:
                assert(dispatch == DispatchResult::Continue);
                break;
        }

        if (screen_ != MenuScreen::Main) {
            return;
        }

        if (page_ == MainMenuItem::LevelEditor) {
            run_level_editor(previous_input);
        } else {
            run_main_menu(previous_input);
        }

        if (errors_.has_fatal()) {
            return;
        }
    }
}

void Application::start_presentation() {
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        window_.show(settings_);
    }
}

void Application::run_main_menu(std::chrono::steady_clock::time_point& previous_input) {
    for (;;) {
        process_input(
            capped_elapsed_seconds(previous_input), nullptr, nullptr, levels::ControlContext::None);

        if (present_menu_frame(DispatchContext::Menu) == DispatchResult::Leave) {
            return;
        }
    }
}

void Application::run_level_editor(std::chrono::steady_clock::time_point& previous_input) {
    LevelEditor editor;
    for (;;) {
        auto const seconds{capped_elapsed_seconds(previous_input)};
        process_input(seconds, nullptr, nullptr, levels::ControlContext::None);
        if (commands_.empty()) {
            editor.advance(seconds);
        }

        if (present_menu_frame(DispatchContext::Editor) == DispatchResult::Leave) {
            return;
        }
    }
}

auto Application::present_menu_frame(DispatchContext context) -> DispatchResult {
    auto const dispatch{dispatch_commands(context, nullptr)};
    if (errors_.has_fatal() || dispatch == DispatchResult::Leave) {
        return DispatchResult::Leave;
    }

    draw_menu();
    auto const after_frame{dispatch_commands(context, nullptr)};
    return errors_.has_fatal() ? DispatchResult::Leave : after_frame;
}

void Application::queue_direct_launch(CliArgs const& args, Strings& strings) {
    auto const level_path{args.command == CliCommand::Benchmark ? args.benchmark.level_path
                          : args.command == CliCommand::Observe ? args.observe.level
                                                                : args.play.level};
    auto source{s7::S7FileIndex::Invalid};
    auto ast{levels::authoring::read_script_file(
        sources_, level_path, std::nullopt, "level-definition", nullptr, &source)};
    auto definition{levels::authoring::parse_level(ast, ast.root, strings)};
    levels::LaunchOptions options;
    if (args.command == CliCommand::Observe) {
        options.observer_camera = args.observe.camera;
    } else if (args.command == CliCommand::Benchmark && !definition.camera()) {
        options.observer_camera = levels::ObserverCameraPose{};
    }

    if (options.observer_camera || definition.camera()) {
        options.control_context = levels::ControlContext::Observer;
    }
    auto const count{level_definitions_.size() + 1};
    require(count <= LevelIndex::invalid, "Too many loaded levels");
    level_definitions_.reserve(count);
    level_sources_.reserve(count);
    auto const handle{append_level(std::move(definition), source)};
    Duration duration;
    if (args.command == CliCommand::Benchmark) {
        options.requested_time_scale = levels::launch::TimeScale::make(args.benchmark.game_speed);
        duration = Duration::make(args.benchmark.simulated_seconds);
    }

    commands_.launch({handle, options, duration});
}

void Application::draw_menu() {
    if (screen_ == MenuScreen::Closed ||
        settings_.launch_display_mode() == LaunchDisplayMode::Headless) {
        return;
    }

    auto const frame{menu_ui_.draw(
        screen_, page_, settings_.applied().video.resolution, devices_.events(), commands_)};
    if (run_mode_ == RunMode::Play && frame.event == MenuUiEvent::ButtonPressed) {
        audio_.play_button_pressed(settings_.applied().audio);
    }
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
void Application::run_level_session(LaunchRequest request,
                                    std::chrono::steady_clock::time_point& previous_input) {
    auto const index{resolve_level(request.level_handle)};
    auto const& definition{level_definitions_[index.value()]};
    auto const& options{request.options};
    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
    };
    auto built{sim::make_level_simulation_init_data(definition, sim::LevelSimInitData{}, timing)};
    capture_exceptions(errors_, [&] {
        std::optional<sim::LevelResult> level_result;
        bridge::LevelFrameStorage frame_storage;
        sim::LevelSim simulation{std::move(built), level_result};
        presentation::LevelPresentationSystems presentation;
        std::chrono::steady_clock::time_point previous_frame{};

        capture_exceptions(errors_, [&] {
            // Schedule the level end.
            if (!level_result && request.duration.seconds() > 0.0) {
                auto const ticks{levels::compile_timer_duration(request.duration,
                                                                simulation.clock().tick_rate())};
                simulation.queue_level_end(ticks);
            }

            input_.set_camera_lock(run_mode_ == RunMode::Benchmark);
            if (screen_ != MenuScreen::Closed) {
                screen_ = MenuScreen::Closed;
                menu_ui_.reset_frame_time();
            }

            auto const dispatch_game_commands = [&] {
                auto const dispatch{dispatch_commands(DispatchContext::Game, nullptr)};
                return !errors_.has_fatal() && dispatch != DispatchResult::Leave;
            };

            auto const poll_and_route_input = [&] {
                process_input(capped_elapsed_seconds(previous_input),
                              &simulation,
                              &presentation,
                              options.control_context);
            };

            {
                // Initialize level presentation.
                auto const source_path{sources_.path(level_sources_[index.value()])};
                auto const setup{
                    bridge::make_level_presentation_setup(definition, source_path, options)};
                auto init{bridge::level_init(setup, simulation)};
                auto frame{bridge::level_frame(simulation, frame_storage)};
                presentation.initialize(definition,
                                        options,
                                        simulation.clock(),
                                        initial_observer_speed(settings_.application().observer),
                                        init,
                                        frame);
            }

            auto const process_frame_input = [&] {
                poll_and_route_input();
                if (!dispatch_game_commands()) {
                    return false;
                }

                if (options.control_context == levels::ControlContext::Player) {
                    simulation.append_player_input(input_.ship_input());
                }
                return true;
            };

            auto const present_frame = [&](double seconds) {
                auto frame{bridge::level_frame(simulation, frame_storage)};
                auto const visual_seconds{simulation.state() == sim::LevelState::Running ||
                                                  !frame.events.ticks.empty()
                                              ? seconds
                                              : 0.0};
                presentation.update(simulation.clock(), visual_seconds, frame);
                draw_menu();
            };

            while (!level_result) {
                IOJ_PROFILE_SCOPE("Application::run_level_session::frame");
                if (!process_frame_input()) {
                    return;
                }

                auto const seconds{capped_elapsed_seconds(previous_frame)};
                level_result = simulation.advance(seconds);
                present_frame(seconds);
            }

            poll_and_route_input();
        });

        capture_exceptions(errors_, [&] {
            if (!level_result && simulation.state() != sim::LevelState::Stopped) {
                level_result = simulation.stop_run(sim::RunOutcome::make_quit());
            }

            assert(level_result);
        });
    });
}

/* **************************************** */
// Viewport
/* **************************************** */
auto Application::dispatch_commands(DispatchContext context, LaunchRequest* request)
    -> DispatchResult {
    for (;;) {
        auto const dispatch{commands_.dispatch(context, screen_, page_, request)};

        switch (dispatch) {
            case DispatchResult::Continue:
            case DispatchResult::Leave:
            case DispatchResult::Launch:
                return dispatch;
            case DispatchResult::ToggleFullscreen:
                if (settings_.launch_display_mode() == LaunchDisplayMode::Headless) {
                    continue;
                }
                window_.toggle_fullscreen();
                [[fallthrough]];
            case DispatchResult::SynchronizeResize:
                window_.synchronize_resize(settings_);
                break;
        }
    }
}

/* **************************************** */
// Input and menu navigation
/* **************************************** */
void Application::process_input(double seconds,
                                sim::LevelSim* simulation,
                                presentation::LevelPresentationSystems* presentation,
                                levels::ControlContext context) {
    IOJ_PROFILE_SCOPE("Application::process_input");
    auto const route{simulation ? level_route(*simulation, context)
                                : InputRoute{InputContext::Menu}};
    auto const window{input_.poll(devices_)};
    if (window.close_requested() || (simulation && level_abort_requested(devices_))) {
        commands_.quit();
        return;
    }

    if (window.viewport_changed()) {
        commands_.synchronize_resize();
    }

    input_.synchronize(devices_, route, MenuInputMode::Navigation);
    input_.map_pending_events(devices_);
    input_.repeat_navigation(devices_, seconds);

    for (std::size_t i{}; i < input_.commands().size(); ++i) {
        auto const command{input_.commands()[i]};
        if (screen_ == MenuScreen::Main && command.kind() != InputCommandKind::ToggleFullscreen) {
            continue;
        }
        switch (command.kind()) {
            case InputCommandKind::ToggleFullscreen:
                commands_.toggle_fullscreen();
                break;
            case InputCommandKind::Action:
                if (simulation) {
                    handle_action(command.action(), *simulation);
                }
                break;
            case InputCommandKind::Capture:
                break;
            case InputCommandKind::Navigation:
                if (simulation && screen_ == MenuScreen::Pause) {
                    navigate_pause(command.navigation(), *simulation);
                }
                break;
        }
    }

    if (simulation && route.context == InputContext::Observer &&
        level_route(*simulation, context).context == InputContext::Observer) {
        presentation->advance_camera(input_.observer_input(), seconds);
    }
}

void Application::navigate_pause(MenuCommand navigation, sim::LevelSim& simulation) {
    using enum MenuCommand;
    switch (navigation) {
        case Up:
        case Previous:
            pause_item_ = cycle_previous(pause_item_);
            return;
        case Down:
        case Next:
            pause_item_ = cycle_next(pause_item_);
            return;
        case Back:
            handle_action(host::PlayerAction::RequestResume, simulation);
            return;
        case Left:
        case Right:
            return;
        case Accept:
            break;
    }

    switch (pause_item_) {
        case host::PauseMenuItem::Resume:
            handle_action(host::PlayerAction::RequestResume, simulation);
            break;
        case host::PauseMenuItem::LevelSelect:
            commands_.return_to_main_menu();
            break;
        case host::PauseMenuItem::Quit:
            commands_.quit();
            break;
    }
}

auto Application::level_route(sim::LevelSim const& simulation, levels::ControlContext context) const
    -> InputRoute {
    if (screen_ != MenuScreen::Closed) {
        return {InputContext::Menu, screen_ == MenuScreen::Pause};
    }

    switch (context) {
        case levels::ControlContext::Observer:
            return {InputContext::Observer};
        case levels::ControlContext::Player: {
            auto const* ship{simulation.player_ship_simulation()};
            if (ship && ship->is_alive(simulation.entity_tables())) {
                return {InputContext::Gameplay};
            }
            break;
        }
        case levels::ControlContext::None:
            break;
    }
    return {InputContext::Menu};
}

void Application::handle_action(host::PlayerAction action, sim::LevelSim& simulation) {
    auto const requested{simulation.requested_state()};
    if (requested == sim::LevelState::Stopped) {
        return;
    }

    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            if (screen_ == MenuScreen::Closed) {
                screen_ = MenuScreen::Pause;
                pause_item_ = host::PauseMenuItem::Resume;
                if (requested == sim::LevelState::Running) {
                    simulation.pause();
                }
            }
            break;
        case RequestResume:
            if (screen_ == MenuScreen::Pause) {
                screen_ = MenuScreen::Closed;
                menu_ui_.reset_frame_time();
                if (requested == sim::LevelState::Paused) {
                    simulation.resume();
                }
            }
            break;
        case ToggleSimulationPause:
            switch (requested) {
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

auto Application::append_level(levels::LevelDefinition&& definition, s7::S7FileIndex source)
    -> LevelHandle {
    auto const index{level_definitions_.size()};
    assert(index == level_sources_.size() && index < LevelIndex::invalid);
    level_definitions_.push_back(std::move(definition));
    level_sources_.push_back(source);
    return LevelHandle{static_cast<std::uint16_t>(index), 0};
}

auto Application::resolve_level(LevelHandle handle) const -> LevelIndex {
    assert(level_definitions_.size() == level_sources_.size());
    assert(handle.generation() == 0);
    assert(handle.index() < level_definitions_.size());
    return LevelIndex{handle.index()};
}
}
