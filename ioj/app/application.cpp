#include "app/application.h"

#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/input/input_system.h"
#include "app/ioj_to_unreal_messages.h"
#include "app/launch_request.h"
#include "app/level_editor.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/bridge/level_catalog.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/bridge/level_score.h>
#include <ioj/duration.h>
#include <ioj/files.h>
#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>
#include <ioj/input/input_command.h>
#include <ioj/input/observer_speed.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/paths.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/profiles/create_profile_result.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/profiling/scope.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_settings_edit_state.h>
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
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

void record_critical_error(ApplicationErrors& errors) {
    errors.fatal(ApplicationErrorKind::CriticalEngineFailure, "Unreal reported a critical error");
}

void record_critical_replies(ApplicationErrors& errors,
                             host::UnrealToIojMessagesView const& incoming) {
    for (auto const message : incoming.order) {
        if (message.kind == host::UnrealToIojMessageKind::CriticalError) {
            record_critical_error(errors);
        }
    }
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
                         std::pmr::memory_resource& memory,
                         Window window,
                         s7::S7Sources sources,
                         PlayerSettings settings,
                         ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         RunMode run_mode)
    : errors_{errors}
    , memory_{memory}
    , window_{std::move(window)}
    , sources_{std::move(sources)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , devices_{*window_.sdl_window(), memory_}
    , input_{settings_.applied().controls, settings_.application().observer, memory_}
    , scripts_directory_{std::move(scripts_directory)}
    , run_mode_{run_mode} {
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

void Application::run(std::wstring const& engine_command_line, CliArgs const& args) {
    if (run_mode_ == RunMode::Play &&
        settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        audio_.initialize();
    }

    ioj_to_unreal_messages_.clear();
    host::UnrealToIojMessagesView incoming{};
    if (auto result{start_engine(window_, engine_command_line, ioj_to_unreal_messages_, incoming)};
        !result) {
        errors_.fatal(ApplicationErrorKind::StartEngine, result.error());
        record_critical_replies(errors_, incoming);
        return;
    }

#if defined(IOJ_WITH_TRACY)
    if (TracyIsStarted) {
        TracyMessageL("Unreal started");
    }
#endif

    capture_exceptions(errors_, [&] { run_application_session(args, incoming); });

    capture_exceptions(errors_, [&] {
        if (auto saved{window_.save_position()}; !saved) {
            errors_.fatal(ApplicationErrorKind::SaveSettings, saved.error());
        }
    });

    incoming = {};
    capture_exceptions(errors_, [&] {
        if (auto status{shutdown_engine(ioj_to_unreal_messages_, incoming)}; !status) {
            errors_.fatal(ApplicationErrorKind::ShutdownEngine, status.error());
        }
    });
    record_critical_replies(errors_, incoming);
}

/* **************************************** */
// Game loop
/* **************************************** */
void Application::run_application_session(CliArgs const& args,
                                          host::UnrealToIojMessagesView& incoming) {
    auto previous_input{std::chrono::steady_clock::now()};
    for (auto const handle : incoming.order) {
        consume_reply(incoming, handle);
        if (errors_.has_fatal()) {
            return;
        }
    }

    if (commands_.empty()) {
        menu_.open(args.command == CliCommand::MainMenu ? MenuScreen::Main : MenuScreen::Closed);
        start_presentation();
        if (errors_.has_fatal()) {
            return;
        }
        tick_presentation(draw_menu(), incoming);
        if (errors_.has_fatal()) {
            return;
        }

#if defined(IOJ_WITH_TRACY)
        if (TracyIsStarted) {
            TracyMessageL("First presentation tick complete");
        }
#endif

        for (auto const handle : incoming.order) {
            consume_reply(incoming, handle);
            if (errors_.has_fatal()) {
                return;
            }
        }
        if (commands_.empty() && args.command != CliCommand::MainMenu) {
            queue_direct_launch(args);
            if (errors_.has_fatal()) {
                return;
            }
        }
    }

    for (;;) {
        LaunchRequest request{};
        auto const dispatch{
            dispatch_commands(DispatchContext::Outside, nullptr, nullptr, &request)};
        if (errors_.has_fatal()) {
            return;
        }

        switch (dispatch) {
            case DispatchResult::Leave:
                return;
            case DispatchResult::Launch: {
                run_level_session(std::move(request), incoming, previous_input);
                if (errors_.has_fatal() || run_mode_ == RunMode::Benchmark) {
                    return;
                }
                continue;
            }
            default:
                assert(dispatch == DispatchResult::Continue);
                break;
        }

        if (menu_.screen() != MenuScreen::Main) {
            return;
        }

        if (menu_.page() == MainMenuItem::LevelEditor) {
            run_level_editor(incoming, previous_input);
        } else {
            run_main_menu(incoming, previous_input);
        }

        if (errors_.has_fatal()) {
            return;
        }
    }
}

void Application::start_presentation() {
    if (phase_ != PresentationPhase::Initializing) {
        errors_.fatal(ApplicationErrorKind::InitializeLevel,
                      "Unreal did not initialize a playable world. See the game log.");
        return;
    }

    ioj_to_unreal_messages_.apply_settings(
        {host::PreferenceOperation::Startup, settings_.view().applied_values.video});
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        if (auto result{window_.show(settings_, ioj_to_unreal_messages_)}; !result) {
            errors_.fatal(ApplicationErrorKind::ConfigureWindow, result.error());
        }
    }
}

void Application::run_main_menu(host::UnrealToIojMessagesView& incoming,
                                std::chrono::steady_clock::time_point& previous_input) {
    for (;;) {
        process_input(capped_elapsed_seconds(previous_input),
                      nullptr,
                      nullptr,
                      levels::ControlContext::None,
                      nullptr);

        if (present_menu_frame(incoming, DispatchContext::Menu) == DispatchResult::Leave) {
            return;
        }
    }
}

void Application::run_level_editor(host::UnrealToIojMessagesView& incoming,
                                   std::chrono::steady_clock::time_point& previous_input) {
    LevelEditor editor;
    for (;;) {
        auto const seconds{capped_elapsed_seconds(previous_input)};
        process_input(seconds, nullptr, nullptr, levels::ControlContext::None, nullptr);
        if (commands_.empty()) {
            editor.advance(seconds);
        }

        if (present_menu_frame(incoming, DispatchContext::Editor) == DispatchResult::Leave) {
            return;
        }
    }
}

auto Application::present_menu_frame(host::UnrealToIojMessagesView& incoming,
                                     DispatchContext context) -> DispatchResult {
    auto const dispatch{dispatch_commands(context, nullptr, nullptr, nullptr)};
    if (errors_.has_fatal() || dispatch == DispatchResult::Leave) {
        return DispatchResult::Leave;
    }

    tick_presentation(draw_menu(), incoming);
    if (errors_.has_fatal()) {
        return DispatchResult::Leave;
    }

    for (auto const handle : incoming.order) {
        consume_reply(incoming, handle);
        if (errors_.has_fatal()) {
            return DispatchResult::Leave;
        }
    }

    auto const after_frame{dispatch_commands(context, nullptr, nullptr, nullptr)};
    return errors_.has_fatal() ? DispatchResult::Leave : after_frame;
}

void Application::queue_direct_launch(CliArgs const& args) {
    auto const& level_path{args.command == CliCommand::Benchmark ? args.benchmark.level_path
                           : args.command == CliCommand::Observe ? args.observe.level
                                                                 : args.play.level};
    auto source{s7::S7FileIndex::Invalid};
    auto definition{
        levels::authoring::DefinitionReader::for_level(level_path)
            .read_script_file(sources_, level_path, "level-definition", nullptr, &source)
            .and_then([&](s7::Ast const& ast) {
                return levels::with_source_path(levels::authoring::parse_level(ast, ast.root),
                                                level_path);
            })};
    if (!definition) {
        errors_.fatal(ApplicationErrorKind::LoadLevel,
                      levels::format_diagnostics(definition.error()));
        return;
    }
    levels::LaunchOptions options;
    if (args.command == CliCommand::Observe) {
        options.observer_camera = args.observe.camera;
    } else if (args.command == CliCommand::Benchmark && !definition->camera()) {
        options.observer_camera = levels::ObserverCameraPose{};
    }

    if (options.observer_camera || definition->camera()) {
        options.control_context = levels::ControlContext::Observer;
    }
    auto const count{level_definitions_.size() + 1};
    if (count > LevelIndex::invalid) {
        errors_.fatal(ApplicationErrorKind::LoadLevel, "Too many loaded levels (maximum 65535).");
        return;
    }
    level_definitions_.reserve(count);
    level_sources_.reserve(count);
    auto const handle{append_level(std::move(*definition), source)};
    Duration duration;
    if (args.command == CliCommand::Benchmark) {
        options.requested_time_scale = levels::launch::TimeScale::make(args.benchmark.game_speed);
        duration = Duration::make(args.benchmark.simulated_seconds);
    }

    commands_.launch({handle, options, duration});
}

auto Application::draw_menu() -> ImDrawData* {
    auto const screen{menu_.screen()};
    if ((screen != MenuScreen::Main && screen != MenuScreen::Pause) ||
        settings_.launch_display_mode() == LaunchDisplayMode::Headless) {
        return nullptr;
    }

    auto const frame{
        menu_ui_.draw(menu_, settings_.applied().video.resolution, devices_.events(), commands_)};
    if (run_mode_ == RunMode::Play && frame.event == MenuUiEvent::ButtonPressed) {
        audio_.play_button_pressed(settings_.applied().audio);
    }

    return frame.draw_data;
}

void Application::tick_presentation(ImDrawData* menu, host::UnrealToIojMessagesView& incoming) {
    IOJ_PROFILE_SCOPE("Application::tick_presentation");
    if (auto engine{tick_engine(ioj_to_unreal_messages_, menu, incoming)}; !engine) {
        errors_.fatal(ApplicationErrorKind::TickEngine, engine.error());
        record_critical_replies(errors_, incoming);
    }
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
void Application::run_level_session(LaunchRequest request,
                                    host::UnrealToIojMessagesView& incoming,
                                    std::chrono::steady_clock::time_point& previous_input) {
    auto const index{resolve_level(request.level_handle)};
    auto const& definition{level_definitions()[index.value()]};
    auto const& options{request.options};
    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
    };
    auto const report_errors = [this](levels::LevelCompilationErrors const& messages) {
        std::string errors;
        for (auto const& message : messages) {
            errors.append(message).push_back('\n');
        }

        errors_.fatal(ApplicationErrorKind::InitializeLevel, errors);
    };

    // Build the level simulation.
    auto built{sim::make_level_simulation_init_data(
        definition, sim::LevelSimInitData{memory_}, timing, memory_)};
    if (!built) {
        report_errors(built.error());
        return;
    }

    capture_exceptions(errors_, [&] {
        std::optional<sim::LevelResult> level_result;
        bridge::LevelFrameStorage frame_storage;
        sim::LevelSim simulation{std::move(*built), memory_, level_result};
        presentation::LevelPresentationSystems presentation{memory_};
        std::chrono::steady_clock::time_point previous_frame{};

        capture_exceptions(errors_, [&] {
            // Schedule the level end.
            if (!level_result && request.duration.seconds() > 0.0) {
                auto const ticks{levels::compile_timer_duration(request.duration,
                                                                simulation.clock().tick_rate())};
                if (!ticks) {
                    report_errors(ticks.error());
                    return;
                }

                simulation.queue_level_end(*ticks);
            }

            input_.set_camera_lock(run_mode_ == RunMode::Benchmark);
            if (menu_.screen() != MenuScreen::Closed) {
                menu_.open(MenuScreen::Closed);
                menu_ui_.reset_frame_time();
            }

            // Request the level world.
            constexpr std::chrono::minutes readiness_timeout{2};
            auto const readiness_deadline{std::chrono::steady_clock::now() + readiness_timeout};
            if (phase_ != PresentationPhase::Initializing) {
                phase_ = PresentationPhase::AwaitingWorld;
                ioj_to_unreal_messages_.open_level();
            }

            auto const dispatch_game_commands = [&] {
                auto const dispatch{dispatch_commands(
                    DispatchContext::Game, &simulation, &previous_frame, nullptr)};
                return !errors_.has_fatal() && dispatch != DispatchResult::Leave;
            };

            auto const tick_unreal = [&] {
                tick_presentation(draw_menu(), incoming);
                if (!errors_.has_fatal()) {
                    consume_level_replies(
                        incoming, simulation, options.control_context, previous_frame);
                }
                return !errors_.has_fatal();
            };

            auto const poll_and_route_input = [&] {
                process_input(capped_elapsed_seconds(previous_input),
                              &simulation,
                              &presentation,
                              options.control_context,
                              &previous_frame);
            };

            auto const continue_startup = [&] {
                if (!dispatch_game_commands()) {
                    return false;
                }

                if (std::chrono::steady_clock::now() >= readiness_deadline) {
                    errors_.fatal(ApplicationErrorKind::AwaitReadiness,
                                  "Timed out waiting for level readiness. See the game log.");
                    return false;
                }
                return true;
            };

            while (phase_ == PresentationPhase::AwaitingWorld) {
                if (!continue_startup() || !tick_unreal()) {
                    return;
                }
                poll_and_route_input();
            }

            if (!continue_startup()) {
                return;
            }

            {
                // Initialize level presentation.
                auto const source_path{path_to_utf8(sources_.path(level_sources_[index.value()]))};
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
                ioj_to_unreal_messages_.initialize_level({init, frame});

                if (!tick_unreal()) {
                    return;
                }
                if (phase_ != PresentationPhase::Presenting) {
                    errors_.fatal(ApplicationErrorKind::InitializeLevel,
                                  "Unreal did not acknowledge level initialization");
                    return;
                }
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
                ioj_to_unreal_messages_.present_frame({visual_seconds, frame});
                return tick_unreal();
            };

            do {
                IOJ_PROFILE_SCOPE("Application::run_level_session::frame");
                if (!process_frame_input()) {
                    return;
                }

                auto const seconds{capped_elapsed_seconds(previous_frame)};
                if (!level_result) {
                    level_result = simulation.advance(seconds);
                }

                if (!present_frame(seconds)) {
                    return;
                }
            } while (!level_result);

            poll_and_route_input();
        });

        if (errors_.has_fatal()) {
            ioj_to_unreal_messages_.clear();
        }

        bool finalized{};
        capture_exceptions(errors_, [&] {
            // Stop the simulation and record the score.
            auto const benchmark{run_mode_ == RunMode::Benchmark};
            if (!level_result && simulation.state() != sim::LevelState::Stopped) {
                level_result = simulation.stop_run(sim::RunOutcome::make_quit());
            }

            assert(level_result);
            auto const score{benchmark ? std::nullopt
                                       : bridge::make_level_score(simulation, *level_result)};
            if (score) {
                auto saved{profiles_.append_score_record(*score)};
                if (saved) {
                    profile_browser_.invalidate();
                } else {
                    errors_.warn(ApplicationErrorKind::SaveScore, saved.error());
                }
            }

            // Release the level world.
            if (phase_ == PresentationPhase::Presenting) {
                phase_ = PresentationPhase::Released;
                ioj_to_unreal_messages_.finish_level();
            }

            finalized = true;
        });
        if (!finalized) {
            ioj_to_unreal_messages_.clear();
        }
    });
}

/* **************************************** */
// Unreal replies
/* **************************************** */
void Application::consume_reply(host::UnrealToIojMessagesView const& incoming,
                                host::UnrealToIojMessageHandle handle) {
    auto const index{handle.index};
    using enum host::UnrealToIojMessageKind;
    switch (handle.kind) {
        case LevelWorldReady:
            phase_ = PresentationPhase::Initializing;
            break;
        case LevelWorldReleased:
            phase_ = PresentationPhase::Released;
            break;
        case LevelInitialized:
            errors_.fatal(ApplicationErrorKind::InitializeLevel,
                          incoming.string(incoming.level_results[index]));
            return;
        case ExitRequested:
            commands_.quit();
            break;
        case ViewportApplied:
            if (!incoming.viewport_results[index].synchronized) {
                errors_.fatal(ApplicationErrorKind::SynchronizeViewport,
                              "Slate or Unreal viewport differs from the host client area");
            }
            break;
        case Applied: {
            auto const& reply{incoming.settings_results[index]};
            auto const error{incoming.string(reply.error)};
            if (reply.operation == host::PreferenceOperation::Startup) {
                if (!error.empty()) {
                    errors_.fatal(ApplicationErrorKind::ApplySettings, error);
                }
            } else {
                finish_preferences(GameSettingCategory::Video, reply.operation, error);
            }
            break;
        }
        case CriticalError:
            record_critical_error(errors_);
            return;
    }
}

void Application::consume_level_replies(host::UnrealToIojMessagesView const& incoming,
                                        sim::LevelSim& simulation,
                                        levels::ControlContext context,
                                        std::chrono::steady_clock::time_point& previous_frame) {
    IOJ_PROFILE_SCOPE("Application::consume_level_replies");
    for (auto const handle : incoming.order) {
        auto const index{handle.index};
        using enum host::UnrealToIojMessageKind;
        switch (handle.kind) {
            case LevelWorldReady:
                if (phase_ == PresentationPhase::AwaitingWorld) {
                    phase_ = PresentationPhase::Initializing;
                }
                break;
            case LevelWorldReleased:
                if (phase_ == PresentationPhase::Initializing ||
                    phase_ == PresentationPhase::Presenting) {
                    phase_ = PresentationPhase::Released;
                    errors_.fatal(ApplicationErrorKind::ReleaseLevelWorld,
                                  "Level world was released unexpectedly");
                    return;
                }
                break;
            case LevelInitialized: {
                if (phase_ != PresentationPhase::Initializing &&
                    phase_ != PresentationPhase::AwaitingWorld) {
                    break;
                }
                auto const error{incoming.string(incoming.level_results[index])};
                if (!error.empty()) {
                    phase_ = PresentationPhase::Released;
                    errors_.fatal(ApplicationErrorKind::InitializeLevel, error);
                    return;
                }
                phase_ = PresentationPhase::Presenting;
                previous_frame = std::chrono::steady_clock::now();
                if (run_mode_ != RunMode::Benchmark &&
                    settings_.application().start_levels_paused) {
                    if (context == levels::ControlContext::Player ||
                        context == levels::ControlContext::Observer) {
                        open_pause(simulation);
                    }
                } else if (simulation.requested_state() == sim::LevelState::Paused) {
                    simulation.resume();
                }
                break;
            }
            default:
                consume_reply(incoming, handle);
                if (errors_.has_fatal()) {
                    return;
                }
                break;
        }
    }
}

/* **************************************** */
// Viewport
/* **************************************** */
auto Application::dispatch_commands(DispatchContext context,
                                    sim::LevelSim* simulation,
                                    std::chrono::steady_clock::time_point* previous_frame,
                                    LaunchRequest* request) -> DispatchResult {
    for (;;) {
        auto const previous_screen{menu_.screen()};
        auto const dispatch{commands_.dispatch(context,
                                               menu_,
                                               settings_,
                                               simulation,
                                               previous_frame,
                                               phase_ == PresentationPhase::Presenting,
                                               request)};
        if (previous_screen != MenuScreen::Closed && menu_.screen() == MenuScreen::Closed) {
            menu_ui_.reset_frame_time();
        }

        switch (dispatch) {
            case DispatchResult::Continue:
            case DispatchResult::Leave:
            case DispatchResult::Launch:
                return dispatch;
            case DispatchResult::ToggleFullscreen:
                if (settings_.launch_display_mode() == LaunchDisplayMode::Headless ||
                    menu_.transaction() != SettingsTransaction::Editing) {
                    continue;
                }
                if (auto result{window_.toggle_fullscreen()}; !result) {
                    errors_.warn(ApplicationErrorKind::ConfigureWindow, result.error());
                    continue;
                }
                [[fallthrough]];
            case DispatchResult::SynchronizeResize: {
                if (auto result{window_.synchronize_resize(settings_, ioj_to_unreal_messages_)};
                    !result) {
                    errors_.fatal(ApplicationErrorKind::SynchronizeViewport, result.error());
                    return DispatchResult::Leave;
                }

                auto const& video{settings_.applied().video};
                menu_.settings_draft().set_running_display({video.window_mode, video.resolution});
                break;
            }
        }
    }
}

/* **************************************** */
// Input and menu navigation
/* **************************************** */
void Application::process_input(double seconds,
                                sim::LevelSim* simulation,
                                presentation::LevelPresentationSystems* presentation,
                                levels::ControlContext context,
                                std::chrono::steady_clock::time_point* previous_frame) {
    IOJ_PROFILE_SCOPE("Application::process_input");
    auto const route{simulation ? level_route(*simulation, context) : menu_route()};
    auto const window{input_.poll(devices_)};
    if (window.close_requested()) {
        commands_.quit();
        return;
    }

    if (window.viewport_changed()) {
        commands_.synchronize_resize();
    }

    input_.synchronize(devices_, route, menu_.input_mode());
    input_.map_pending_events(devices_);
    input_.repeat_navigation(devices_, seconds);

    for (std::size_t i{}; i < input_.commands().size(); ++i) {
        auto const command{input_.commands()[i]};
        if (menu_.screen() == MenuScreen::Main &&
            command.kind() != InputCommandKind::ToggleFullscreen) {
            continue;
        }
        switch (command.kind()) {
            case InputCommandKind::ToggleFullscreen:
                commands_.toggle_fullscreen();
                break;
            case InputCommandKind::Action:
                if (simulation && phase_ == PresentationPhase::Presenting) {
                    handle_action(command.action(), *simulation, *previous_frame);
                }
                break;
            case InputCommandKind::Capture: {
                auto& draft{menu_.settings_draft()};
                draft.capture_binding(command.capture());
                break;
            }
            case InputCommandKind::Navigation:
                dispatch_menu_command(command.navigation());
                break;
        }
    }

    if (simulation && route.context == InputContext::Observer &&
        level_route(*simulation, context).context == InputContext::Observer) {
        presentation->advance_camera(input_.observer_input(), seconds);
    }
}

void Application::dispatch_menu_command(MenuCommand navigation) {
    auto& draft{menu_.settings_draft()};
    if (draft.binding_edit().prompt != BindingPrompt::Closed) {
        draft.navigate_binding(navigation);
        return;
    }

    if (menu_.screen() == MenuScreen::Pause &&
        (menu_.focus().kind == MenuTarget::Kind::PauseItem || navigation == MenuCommand::Back) &&
        !menu_.navigation_blocked()) {
        if (auto item{menu_.navigate_pause(navigation)}) {
            request_navigation(MenuDestination::make_pause_item(*item));
        }
    } else if (auto update{menu_.navigate(navigation, settings_.view())}) {
        apply_menu(std::move(*update));
    }
}

auto Application::menu_route() const -> InputRoute {
    return {InputContext::Menu, menu_.screen() == MenuScreen::Pause && !menu_.navigation_blocked()};
}

auto Application::level_route(sim::LevelSim const& simulation, levels::ControlContext context) const
    -> InputRoute {
    if (menu_.screen() != MenuScreen::Closed || phase_ != PresentationPhase::Presenting) {
        return menu_route();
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
    return menu_route();
}

void Application::handle_action(host::PlayerAction action,
                                sim::LevelSim& simulation,
                                std::chrono::steady_clock::time_point& previous_frame) {
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            open_pause(simulation);
            break;
        case RequestResume:
            if (menu_.screen() == MenuScreen::Pause && !menu_.navigation_blocked()) {
                request_navigation(MenuDestination::make_pause_item(host::PauseMenuItem::Resume));
            }
            break;
        case ToggleSimulationPause:
            switch (simulation.requested_state()) {
                case sim::LevelState::Running:
                    simulation.pause();
                    break;
                case sim::LevelState::Paused:
                    simulation.resume();
                    previous_frame = std::chrono::steady_clock::now();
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

void Application::open_pause(sim::LevelSim& simulation) {
    if (menu_.screen() != MenuScreen::Closed || simulation.state() == sim::LevelState::Stopped) {
        return;
    }

    menu_.open(MenuScreen::Pause);
    if (simulation.requested_state() == sim::LevelState::Running) {
        simulation.pause();
    }
}

void Application::request_navigation(MenuDestination destination) {
    if (menu_.confirm_navigation(destination)) {
        return;
    }

    commands_.navigate(destination);
}

void Application::apply_menu(MenuUpdate update) {
    if (update.operation != MenuOperation::Activate) {
        return;
    }
    auto const& target{update.target};
    if (target.kind == MenuTarget::Kind::PauseItem) {
        request_navigation(MenuDestination::make_pause_item(target.pause_item()));
        return;
    }
    if (target.kind == MenuTarget::Kind::Page) {
        request_navigation(MenuDestination::make_page(target.page()));
        return;
    }
    if (target.kind == MenuTarget::Kind::Profile || target.kind == MenuTarget::Kind::Outcome) {
        publish_profiles();
    }
    if (target.kind != MenuTarget::Kind::Control) {
        return;
    }
    using enum MenuControl;
    switch (target.control()) {
        case ReturnToLevels:
            commands_.return_to_main_menu();
            break;
        case Launch: {
            auto const definitions{level_definitions()};
            auto const& selected_level{menu_.selected_level()};
            auto const entry{
                std::ranges::find_if(definitions, [&selected_level](auto const& candidate) {
                    return candidate.metadata().id.value == selected_level;
                })};
            Duration duration;
            auto const options{menu_.launch_options(duration)};
            if (!options) {
                return;
            }
            if (entry == definitions.end()) {
                errors_.warn(ApplicationErrorKind::LoadLevel,
                             "The selected level is no longer available.");
                return;
            }
            auto const index{static_cast<std::uint16_t>(entry - definitions.begin())};
            commands_.launch({LevelHandle{index, level_generation_}, *options, duration});
            break;
        }
        case Save:
        case Apply:
            apply_preferences();
            break;
        case Stay:
        case Discard:
            commands_.close_settings_prompt(menu_,
                                            target.control() == Discard
                                                ? SettingsPromptResult::Discard
                                                : SettingsPromptResult::Stay);
            break;
        case ConfirmCreate:
        case ActivateProfile:
        case RefreshProfiles:
        case ResetProfile:
            profile_action(target.control());
            break;
        default:
            break;
    }
}

/* **************************************** */
// Preferences
/* **************************************** */
void Application::apply_preferences() {
    auto& draft{menu_.settings_draft()};
    auto const category{settings_category(menu_.page())};
    if (!category || menu_.transaction() == SettingsTransaction::Saving || !draft.is_dirty()) {
        return;
    }

    auto const& values{draft.pending()};
    menu_.set_transaction(SettingsTransaction::Saving);
    if (*category == GameSettingCategory::Video) {
        ioj_to_unreal_messages_.apply_settings({host::PreferenceOperation::Save, values.video});
        return;
    }
    finish_preferences(*category, host::PreferenceOperation::Save, {});
}

void Application::finish_preferences(GameSettingCategory category,
                                     host::PreferenceOperation operation,
                                     std::string_view error) {
    auto& draft{menu_.settings_draft()};
    if (operation == host::PreferenceOperation::Restore) {
        if (!error.empty()) {
            errors_.warn(ApplicationErrorKind::ApplySettings, error);
        }
        return;
    }
    auto const& values{draft.pending()};
    auto const& original{draft.applied()};
    if (!error.empty()) {
        errors_.warn(ApplicationErrorKind::ApplySettings, error);
    } else if (auto saved{settings_.save_category(category, values, original)}; !saved) {
        errors_.warn(ApplicationErrorKind::SaveSettings, saved.error());
    } else {
        switch (category) {
            case GameSettingCategory::Video:
                settings_.apply(values.video);
                break;
            case GameSettingCategory::Audio:
                settings_.apply(values.audio);
                break;
            case GameSettingCategory::Controls:
                settings_.apply(values.controls);
                input_.refresh_bindings(devices_);
                break;
            default:
                break;
        }
        draft.begin(settings_.view().applied_values, settings_.view().defaults);
        commands_.close_settings_prompt(menu_, SettingsPromptResult::Saved);
        return;
    }

    menu_.set_transaction(SettingsTransaction::Editing);
    if (category == GameSettingCategory::Video) {
        ioj_to_unreal_messages_.apply_settings(
            {host::PreferenceOperation::Restore, original.video});
    }
}

/* **************************************** */
// Level catalog
/* **************************************** */
void Application::publish_catalog() {
    auto const& scripts_directory{scripts_directory_};
    clear_levels();
    auto const catalog_path{paths::catalog(scripts_directory)};
    auto loaded{levels::authoring::DefinitionReader{}.read_root_file(sources_, catalog_path)};
    if (!loaded) {
        menu_.clear_catalog();
        errors_.warn(ApplicationErrorKind::LoadCatalog, levels::format_diagnostics(loaded.error()));
        return;
    }

    auto rows{bridge::make_catalog_rows(
        *loaded, profiles_.active_records(), settings_.application().unlock_all_levels)};
    auto const count{static_cast<std::size_t>(
        std::ranges::count(rows.levels, true, &presentation::LevelListing::unlocked))};
    if (count > LevelIndex::invalid) {
        menu_.clear_catalog();
        errors_.warn(ApplicationErrorKind::LoadCatalog,
                     "Too many unlocked levels (maximum 65535).");
        return;
    }
    std::vector<CatalogControl> entries;
    auto& levels{loaded->levels};
    auto const level_count{levels.entries.size()};
    assert(rows.levels.size() == level_count);
    for (auto const& campaign : rows.campaigns) {
        for (auto const& id : campaign.level_ids) {
            auto const it{std::ranges::find_if(rows.levels, [&](auto const& row) {
                return row.metadata && row.metadata->id == id;
            })};
            if (it != rows.levels.end()) {
                entries.push_back({id.value, it->category, it->unlocked});
            }
        }
    }
    for (std::size_t i{}; i < level_count; ++i) {
        auto const& row{rows.levels[i]};
        if (!row.metadata) {
            auto const& entry{levels.entries[i]};
            auto const& path{row.source != s7::S7FileIndex::Invalid
                                 ? sources_.path(row.source)
                                 : levels.diagnostics[entry.index].front().source_path};
            entries.push_back({path_to_utf8(path), row.category, row.unlocked});
        } else if (!std::ranges::contains(entries, row.metadata->id.value, &CatalogControl::id)) {
            entries.push_back({row.metadata->id.value, row.category, row.unlocked});
        }
    }
    menu_.replace_catalog(std::move(entries), settings_.view());

    auto const unlocked_count{static_cast<std::uint32_t>(count)};
    level_definitions_.reserve(unlocked_count);
    level_sources_.reserve(unlocked_count);
    for (std::size_t i{}; i < level_count; ++i) {
        auto const& row{rows.levels[i]};
        if (row.unlocked) {
            append_level(std::move(levels.definitions[levels.entries[i].index]), row.source);
        }
    }
}

void Application::clear_levels() {
    level_definitions_.clear();
    level_sources_.clear();
    ++level_generation_;
}

auto Application::append_level(levels::LevelDefinition&& definition, s7::S7FileIndex source)
    -> LevelHandle {
    auto const index{level_definitions_.size()};
    assert(index == level_sources_.size() && index < LevelIndex::invalid);
    level_definitions_.push_back(std::move(definition));
    level_sources_.push_back(source);
    return LevelHandle{static_cast<std::uint16_t>(index), level_generation_};
}

auto Application::resolve_level(LevelHandle handle) const -> LevelIndex {
    assert(level_definitions_.size() == level_sources_.size());
    assert(handle.generation() == level_generation_);
    assert(handle.index() < level_definitions_.size());
    return LevelIndex{handle.index()};
}

/* **************************************** */
// Profiles
/* **************************************** */
void Application::publish_profiles() {
    auto const profile_ids{profiles_.profile_ids()};
    auto const& active_profile_id{profiles_.active_profile_id()};
    menu_.replace_profiles(std::vector(std::from_range, profile_ids), active_profile_id);
    auto const& selected_profile_id{menu_.selected_profile_id()};
    if (!selected_profile_id.empty()) {
        if (auto report{profile_browser_.load_profile_report(profiles_, selected_profile_id)};
            !report) {
            errors_.warn(ApplicationErrorKind::OpenProfiles, report.error());
        }
    }
    std::vector<std::string> outcome_ids;
    if (auto const* report{profile_browser_.loaded_profile_report()};
        report && report->profile_id.ref() == selected_profile_id) {
        for (auto const& row : report->outcomes) {
            outcome_ids.push_back(row.outcome_id);
        }
    }
    menu_.replace_outcomes(std::move(outcome_ids));
}

void Application::profile_action(MenuControl action) {
    using Result = CreateProfileResult;
    auto result{Result::succeeded};
    std::string detail;
    switch (action) {
        case MenuControl::ConfirmCreate: {
            auto created{profiles_.create_profile(menu_.profile_display_name())};
            result = created.result;
            detail = std::move(created.error);
            if (result == Result::succeeded) {
                menu_.select_profile_page(ProfilePage::Browse);
            }
            break;
        }
        case MenuControl::ActivateProfile:
            if (auto saved{profiles_.activate_profile(menu_.selected_profile_id())}; !saved) {
                detail = std::move(saved.error());
                result = Result::persistence_failed;
            }
            break;
        case MenuControl::ResetProfile:
#if IOJ_SHIPPING
            return;
#else
            if (auto saved{profiles_.reset_test_profile(sample_profile_records())}; !saved) {
                detail = std::move(saved.error());
                result = Result::persistence_failed;
            }
            break;
#endif
        case MenuControl::RefreshProfiles:
            if (auto loaded{profiles_.refresh()}; !loaded) {
                detail = std::move(loaded.error());
                result = Result::persistence_failed;
            }
            break;
        default:
            std::unreachable();
    }
    if (result == Result::succeeded) {
        profile_browser_.invalidate();
        if (action != MenuControl::RefreshProfiles) {
            menu_.select_profile(profiles_.active_profile_id());
        }
    } else if (result == Result::persistence_failed) {
        auto const reason{action == MenuControl::RefreshProfiles
                              ? ApplicationErrorKind::OpenProfiles
                              : ApplicationErrorKind::SaveProfile};
        errors_.warn(reason, detail);
    }
    publish_profiles();
}
}
