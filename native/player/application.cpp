#include "player/application.h"

#include "player/active_level.h"
#include "player/application_errors.h"
#include "player/application_work.h"
#include "player/cli_args.h"
#include "player/engine.h"
#include "player/input/input_system.h"
#include "player/run_mode.h"
#include "player/startup_timings.h"
#include "player/window.h"
#include <ioj/bridge/completed_level.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/host/messages.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/profiles/level_score.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/system_capabilities.h>

#include <sandbox/simulation_benchmark/benchmark_runner.hpp>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <utility>

namespace ioj {
namespace {
auto capture_exceptions(ApplicationErrors& errors, auto operation) -> ApplicationResult {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        return operation();
    } catch (std::exception const& error) {
        return std::unexpected{errors.add(ApplicationError::UnexpectedException, error.what())};
    } catch (...) {
        return std::unexpected{errors.add(ApplicationError::UnexpectedException,
                                          "Unexpected exception while running the game")};
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

auto lifecycle_result(host::UnrealMessageKind kind, ApplicationErrors& errors)
    -> ApplicationResult {
    using enum host::UnrealMessageKind;
    switch (kind) {
        case CriticalError:
            return std::unexpected{errors.add(ApplicationError::CriticalEngineFailure,
                                              "Unreal reported a critical error")};
        case MainMenuFailed:
            return std::unexpected{
                errors.add(ApplicationError::PresentMainMenu,
                           "Unreal could not initialize the main menu. See the game log.")};
        case PausePresentationFailed:
            return std::unexpected{
                errors.add(ApplicationError::PresentPause,
                           "Could not update the pause presentation. See the game log.")};
        default:
            return {};
    }
}

void include_lifecycle_failures(ApplicationErrors& errors,
                                ApplicationResult& result,
                                host::UnrealMessages const& incoming) {
    for (auto const message : incoming.order) {
        errors.include_failure(result, lifecycle_result(message.kind, errors));
    }
}
}
/* **************************************** */
// Process lifecycle
/* **************************************** */
Application::Application(ApplicationErrors& errors,
                         std::pmr::memory_resource& memory,
                         Window window,
                         PlayerSettings settings,
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         std::unique_ptr<levels::authoring::CatalogReadResult> initial_catalog,
                         RunMode run_mode)
    : errors_{errors}
    , memory_{memory}
    , work_{memory_}
    , window_{std::move(window)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , endpoint_{memory_}
    , input_{*window_.sdl_window(),
             settings_.applied().controls,
             settings_.application().observer,
             endpoint_,
             memory_}
    , scripts_directory_{std::move(scripts_directory)}
    , initial_catalog_{std::move(initial_catalog)}
    , available_levels_{&memory_}
    , run_mode_{run_mode} {
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

auto Application::run(std::wstring const& engine_command_line,
                      CliArgs const& args,
                      StartupTimings& timings) -> ApplicationResult {
    endpoint_.clear();
    auto const capabilities{query_system_capabilities()};
    timings.mark("Query system capabilities");
    endpoint_.present_capabilities(capabilities);
    endpoint_.present_keyboard(input_.keyboard());
    endpoint_.present_menu(menu_.presentation());
    publish_settings();
    host::UnrealMessages incoming{};
    timings.mark("Publish initial presentation state");
    if (auto result{start_engine(
            window_, engine_command_line, settings_.launch_display_mode(), endpoint_, incoming)};
        !result) {
        auto failure{err<ApplicationResult>(
            errors_.add(ApplicationError::StartEngine, std::move(result.error())))};
        include_lifecycle_failures(errors_, failure, incoming);
        return failure;
    }

    timings.mark("Start Unreal");
    auto result{capture_exceptions(
        errors_, [&] { return run_application_session(args, incoming, timings); })};
    errors_.include_failure(result, capture_exceptions(errors_, [&]() -> ApplicationResult {
                                if (auto saved{window_.save_position()}; !saved) {
                                    return std::unexpected{errors_.add(
                                        ApplicationError::SaveSettings, std::move(saved.error()))};
                                }
                                return {};
                            }));

    incoming = {};
    auto shutdown{capture_exceptions(errors_, [&]() -> ApplicationResult {
        if (auto status{shutdown_engine(window_, endpoint_, incoming)}; !status) {
            return std::unexpected{
                errors_.add(ApplicationError::ShutdownEngine, std::move(status.error()))};
        }
        return {};
    })};
    errors_.include_failure(result, shutdown);
    include_lifecycle_failures(errors_, result, incoming);
    return result;
}

/* **************************************** */
// Endpoint replies
/* **************************************** */
auto Application::consume_reply(host::UnrealMessages const& incoming,
                                host::UnrealMessageHandle handle) -> ApplicationResult {
    auto const& menu{menu_.presentation()};
    auto const index{handle.index};
    using enum host::UnrealMessageKind;
    switch (handle.kind) {
        case MainMenuReady:
            if (phase_ == PresentationPhase::Starting || phase_ == PresentationPhase::Returning) {
                phase_ = PresentationPhase::MainMenu;
            }
            break;
        case ExitRequested:
            work_.order.push_back(ApplicationWork::make_quit());
            break;
        case Hit:
            if (auto update{menu_.activate(incoming.hits[index].copy(),
                                           settings_.view(),
                                           window_.supported_resolutions())}) {
                apply_menu(std::move(*update));
            }
            break;
        case PauseInteraction: {
            auto const event{incoming.pause_events[index]};
            if (menu.screen != MenuScreen::Pause) {
                break;
            }
            switch (event.kind) {
                case host::PauseWidgetEventKind::Activate:
                    if (!menu.navigation_blocked()) {
                        request_navigation(MenuDestination::make_pause_item(event.item));
                    }
                    break;
                case host::PauseWidgetEventKind::Select:
                    if (menu_.select_pause_item(event.item)) {
                        endpoint_.present_menu(menu);
                    }
                    break;
                case host::PauseWidgetEventKind::ContentFocused:
                    if (!menu.navigation_blocked() &&
                        menu.focus.kind == MenuTarget::Kind::PauseItem) {
                        menu_.select(menu_.primary_target(settings_.view()));
                        endpoint_.present_menu(menu);
                    }
                    break;
            }
            break;
        }
        case Setting: {
            if (!menu.navigation_blocked() && incoming.with_setting_value(handle, [&](auto value) {
                    return settings_.view().set_setting(menu_.settings_draft(),
                                                        handle.setting,
                                                        value,
                                                        window_.supported_resolutions());
                })) {
                menu_.select(handle.setting);
                present_menu({menu.focus, MenuOperation::RefreshSettings});
            }
            break;
        }
        case EditText: {
            auto const& edit{incoming.edits[index]};
            if (auto update{menu_.edit_text(edit.control, std::string{edit.value})}) {
                present_menu(std::move(*update));
            }
            break;
        }
        case RefreshCatalog:
            publish_catalog();
            break;
        case RefreshProfiles:
            profile_action(MenuControl::RefreshProfiles);
            break;
        case ResetTestProfile:
            profile_action(MenuControl::ResetProfile);
            break;
        case ViewportApplied:
            if (auto result{finish_viewport(incoming.viewport_results[index])}; !result) {
                return result;
            }
            break;
        case Applied: {
            auto const& reply{incoming.settings_results[index]};
            if (reply.operation == host::PreferenceOperation::Startup) {
                if (!reply.error.empty()) {
                    return std::unexpected{
                        errors_.add(ApplicationError::ApplySettings, std::string{reply.error})};
                }
            } else {
                finish_preferences(reply);
            }
            break;
        }
        case LevelInitialized:
        case LevelWorldReady:
        case LevelWorldReleased:
        case Action:
            break;
        case MainMenuFailed:
        case CriticalError:
        case PausePresentationFailed:
            return lifecycle_result(handle.kind, errors_);
    }
    return {};
}

auto Application::consume_level_replies(host::UnrealMessages const& incoming, ActiveLevel& level)
    -> ApplicationResult {
    for (auto const handle : incoming.order) {
        auto const index{handle.index};
        using enum host::UnrealMessageKind;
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
                    work_.recover_to_main_menu(
                        errors_.add(ApplicationError::ReleaseLevelWorld,
                                    "Level world was released unexpectedly"));
                }
                break;
            case Action:
                if (phase_ == PresentationPhase::Presenting) {
                    handle_action(incoming.actions[index], level);
                }
                break;
            case LevelInitialized: {
                if (phase_ != PresentationPhase::Initializing &&
                    phase_ != PresentationPhase::AwaitingWorld) {
                    break;
                }
                auto const& error{incoming.level_results[index]};
                if (!error.empty()) {
                    phase_ = PresentationPhase::Released;
                    work_.recover_to_main_menu(
                        errors_.add(ApplicationError::InitializeLevel, std::string{error}));
                    break;
                }
                phase_ = PresentationPhase::Presenting;
                level.previous_frame = std::chrono::steady_clock::now();
                if (run_mode_ != RunMode::Benchmark &&
                    settings_.application().flags.start_levels_paused()) {
                    auto const context{level.control_context()};
                    if (context == levels::ControlContext::Player ||
                        context == levels::ControlContext::Observer) {
                        open_pause(level);
                    }
                } else if (level.simulation.requested_state() == sim::LevelState::Paused) {
                    level.simulation.resume();
                }
                break;
            }
            default:
                if (auto result{consume_reply(incoming, handle)}; !result) {
                    return result;
                }
                break;
        }
    }
    return {};
}

void Application::show_error(ApplicationError reason, std::string message) {
    auto const error{errors_.add(reason, std::move(message))};
    endpoint_.show_error(errors_.message(error));
}

void Application::open_main_menu(std::string error) {
    menu_.open(MenuScreen::Main, !menu_.presentation().selected_level.empty());
    endpoint_.present_menu(menu_.presentation());
    readiness_deadline_ = std::chrono::steady_clock::now() + readiness_timeout;
    phase_ = PresentationPhase::Returning;
    endpoint_.open_menu(std::move(error));
}

/* **************************************** */
// Game loop
/* **************************************** */
auto Application::run_application_session(CliArgs const& args,
                                          host::UnrealMessages& incoming,
                                          StartupTimings& timings) -> ApplicationResult {
    memory::BumpResource arena{memory::BumpResource::default_capacity_bytes, memory_};
    timings.mark("Allocate level arena");
    auto previous_input{std::chrono::steady_clock::now()};
    bool startup{true};
    std::size_t benchmark_index{};
    bool direct_launch_pending{args.command != CliCommand::Menu};

    for (;;) {
        for (auto const handle : incoming.order) {
            if (auto result{consume_reply(incoming, handle)}; !result) {
                return result;
            }
        }

        if (startup || direct_launch_pending) {
            auto const quitting{
                std::ranges::contains(work_.order, LoopControl::Quit, &ApplicationWork::kind)};
            if (!quitting) {
                if (startup) {
                    initial_catalog_.reset();
                    timings.mark("Consume initial engine replies");
                }
                auto result{startup ? start_presentation() : queue_direct_launch(args)};
                if (!result) {
                    return result;
                }
            }
            if (!startup) {
                direct_launch_pending = false;
            }
        }

        if (!startup) {
            if (auto result{process_input(previous_input)}; !result) {
                return result;
            }
        }
        if (!startup && run_mode_ == RunMode::ExitWhenReady &&
            phase_ == PresentationPhase::MainMenu && work_.order.empty()) {
            std::println("Ready: MainMenu");
            return {};
        }

        std::size_t next_work{};
        while (next_work < work_.order.size()) {
            auto const item{work_.order[next_work++]};
            if (auto result{check_probe_transition(item)}; !result) {
                return result;
            }
            switch (item.kind()) {
                case LoopControl::Launch: {
                    auto request{std::move(work_.launches[item.launch().value()])};
                    available_levels_.clear();
                    std::optional<simulation_benchmark::BenchmarkOptions> benchmark;
                    if (args.command == CliCommand::Benchmark) {
                        benchmark = simulation_benchmark::options_for_run(args.benchmark,
                                                                          benchmark_index++);
                    }
                    if (auto result{run_level_session(std::move(request),
                                                      benchmark ? &*benchmark : nullptr,
                                                      arena,
                                                      incoming,
                                                      next_work,
                                                      previous_input)};
                        !result) {
                        return result;
                    }
                    if (benchmark) {
                        if (benchmark_index == simulation_benchmark::run_count(args.benchmark)) {
                            return {};
                        }
                        if (auto next{queue_direct_launch(args)}; !next) {
                            return next;
                        }
                    }
                    break;
                }
                case LoopControl::ReturnToMainMenu:
                    open_main_menu();
                    break;
                case LoopControl::RecoverToMainMenu:
                    open_main_menu(errors_.message(item.recover_to_main_menu()));
                    break;
                case LoopControl::Quit:
                case LoopControl::Ready:
                    return {};
                case LoopControl::CloseSettingsPrompt:
                case LoopControl::Navigate:
                    dispatch_menu_work(item);
                    break;
                case LoopControl::Completed:
                    break;
            }
        }
        work_.finish_batch();

        if (phase_ == PresentationPhase::Returning &&
            std::chrono::steady_clock::now() >= readiness_deadline_) {
            return std::unexpected{
                errors_.add(ApplicationError::PresentMainMenu,
                            "Timed out waiting to return to the main menu. See the game log.")};
        }

        if (startup) {
            timings.mark("Prepare initial menu presentation");
        }
        window_.queue_activations(endpoint_);
        if (auto result{tick_presentation(incoming)}; !result) {
            return result;
        }
        if (startup) {
            timings.mark("First Unreal tick");
            timings.report();
            startup = false;
        }
    }
}
auto Application::start_presentation() -> ApplicationResult {
    if (phase_ != PresentationPhase::MainMenu) {
        return std::unexpected{
            errors_.add(ApplicationError::PresentMainMenu,
                        "Unreal did not initialize a playable world. See the game log.")};
    }

    for (auto category : {GameSettingCategory::Video, GameSettingCategory::Audio}) {
        endpoint_.apply_settings(
            {host::PreferenceOperation::Startup, category, settings_.view().applied_values});
    }
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        if (auto result{window_.show(settings_, endpoint_)}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::ConfigureWindow, std::move(result.error()))};
        }
        publish_settings();
    }
    return {};
}
auto Application::queue_direct_launch(CliArgs const& args) -> ApplicationResult {
    auto const& level_path{args.command == CliCommand::Benchmark ? args.benchmark.level_path
                           : args.command == CliCommand::Observe ? args.observe.level
                                                                 : args.play.level};
    auto definition{
        levels::authoring::DefinitionReader::for_level(level_path).read_level_file(level_path)};
    if (!definition) {
        return std::unexpected{errors_.add(ApplicationError::LoadLevel,
                                           levels::format_diagnostics(definition.error()))};
    }
    levels::LaunchOptions options;
    if (args.command == CliCommand::Observe) {
        options.observer_camera = args.observe.camera;
    }

    if (args.command == CliCommand::Observe || definition->camera()) {
        options.control_context = levels::ControlContext::Observer;
    }
    if (args.command == CliCommand::Benchmark) {
        options.control_context = levels::ControlContext::Benchmark;
    }
    work_.launch({{std::move(*definition), path_to_utf8(level_path)}, options, true});
    return {};
}
auto Application::tick_presentation(host::UnrealMessages& incoming) -> ApplicationResult {
    if (auto engine{tick_engine(endpoint_, incoming)}; !engine) {
        auto failure{err<ApplicationResult>(
            errors_.add(ApplicationError::TickEngine, std::move(engine.error())))};
        include_lifecycle_failures(errors_, failure, incoming);
        return failure;
    }
    return {};
}
auto Application::check_probe_transition(ApplicationWork item) -> ApplicationResult {
    if (run_mode_ == RunMode::ExitWhenReady || run_mode_ == RunMode::Benchmark) {
        switch (item.kind()) {
            case LoopControl::ReturnToMainMenu:
                return std::unexpected{
                    errors_.add(ApplicationError::AwaitReadiness, "Level startup was cancelled")};
            case LoopControl::RecoverToMainMenu:
                return std::unexpected{item.recover_to_main_menu()};
            case LoopControl::Quit:
                return std::unexpected{errors_.add(ApplicationError::AwaitReadiness,
                                                   "Engine exited before readiness")};
            default:
                break;
        }
    }
    return {};
}
void Application::dispatch_menu_work(ApplicationWork item) {
    if (item.kind() == LoopControl::Navigate) {
        dispatch_navigation(item.navigate());
    } else {
        assert(item.kind() == LoopControl::CloseSettingsPrompt);
        if (menu_.presentation().transaction == SettingsTransaction::Closing) {
            present_menu(menu_.close_settings_prompt(item.close_settings_prompt()));
        }
    }
}

void Application::dispatch_level_menu_work(ApplicationWork item, ActiveLevel& level) {
    if (item.kind() == LoopControl::Navigate &&
        item.navigate() == MenuDestination::make_pause_item(host::PauseMenuItem::Resume)) {
        if (phase_ == PresentationPhase::Presenting &&
            menu_.presentation().screen == MenuScreen::Pause) {
            resume_from_pause(level);
        }
        return;
    }
    dispatch_menu_work(item);
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
auto Application::run_level_session(LaunchRequest request,
                                    simulation_benchmark::BenchmarkOptions const* benchmark,
                                    memory::BumpResource& arena,
                                    host::UnrealMessages& incoming,
                                    std::size_t& next_work,
                                    std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    auto const launch_failure =
        [this, direct = request.direct](std::string message) -> ApplicationResult {
        auto const error{errors_.add(ApplicationError::InitializeLevel, std::move(message))};
        if (direct) {
            return std::unexpected{error};
        }
        work_.recover_to_main_menu(error);
        return {};
    };
    auto const& options{request.options};
    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
        .duration = options.simulated_duration,
    };
    auto built{benchmark ? simulation_benchmark::compile_workload(
                               request.level.definition, *benchmark, memory_)
                         : sim::make_level_simulation_init_data(
                               request.level.definition, sim::LevelSimInitData{memory_}, timing)};
    if (!built) {
        std::string errors;
        for (auto const& message : built.error()) {
            errors.append(message).push_back('\n');
        }

        return launch_failure(std::move(errors));
    }

    ApplicationResult result;
    auto const constructed{capture_exceptions(errors_, [&]() -> ApplicationResult {
        std::optional<sim::LevelResult> tick_zero_end_result;
        ActiveLevel level{arena, std::move(request), std::move(*built), tick_zero_end_result};
        bool show_results{};
        result = capture_exceptions(errors_, [&]() -> ApplicationResult {
            if (tick_zero_end_result) {
                work_.complete_level(*tick_zero_end_result);
            }
            menu_.begin_level();
            endpoint_.present_menu(menu_.presentation());
            readiness_deadline_ = std::chrono::steady_clock::now() + readiness_timeout;
            phase_ = PresentationPhase::AwaitingWorld;
            endpoint_.open_level();
            return run_level_turns(
                level, benchmark, incoming, next_work, previous_input, show_results);
        });
        close_level(level, show_results, result);
        return {};
    })};
    if (!constructed) {
        return launch_failure(errors_.message(constructed.error()));
    }
    return result;
}
auto Application::run_level_turns(ActiveLevel& level,
                                  simulation_benchmark::BenchmarkOptions const* benchmark,
                                  host::UnrealMessages& incoming,
                                  std::size_t& next_work,
                                  std::chrono::steady_clock::time_point& previous_input,
                                  bool& show_results) -> ApplicationResult {
    for (;;) {
        // Leave lifecycle commands for the session after this level is destroyed.
        while (next_work < work_.order.size()) {
            auto const item{work_.order[next_work]};
            if (auto result{check_probe_transition(item)}; !result) {
                return result;
            }
            switch (item.kind()) {
                case LoopControl::Navigate:
                case LoopControl::CloseSettingsPrompt:
                    dispatch_level_menu_work(item, level);
                    break;
                case LoopControl::Completed:
                    if (show_results) {
                        ++next_work;
                        return {};
                    }
                    break;
                case LoopControl::ReturnToMainMenu:
                case LoopControl::RecoverToMainMenu:
                    menu_.remember_level(level.simulation.level_metadata().id.value);
                    return {};
                case LoopControl::Ready:
                    std::println("Ready: {}", level.source.source_path);
                    return {};
                case LoopControl::Quit:
                case LoopControl::Launch:
                    return {};
            }
            ++next_work;
        }
        work_.finish_batch();
        next_work = 0;

        if ((phase_ == PresentationPhase::AwaitingWorld ||
             phase_ == PresentationPhase::Initializing) &&
            std::chrono::steady_clock::now() >= readiness_deadline_) {
            work_.recover_to_main_menu(
                errors_.add(ApplicationError::AwaitReadiness,
                            "Timed out waiting for level readiness. See the game log."));
            continue;
        }

        if (benchmark && phase_ == PresentationPhase::Presenting) {
            return run_rendered_benchmark(level, *benchmark, incoming, previous_input);
        }
        window_.queue_activations(endpoint_);
        prepare_level_frame(level);
        auto const completed_frame{phase_ == PresentationPhase::Presenting &&
                                   work_.has_level_result()};
        if (auto result{tick_presentation(incoming)}; !result) {
            return result;
        }
        if (auto result{consume_level_replies(incoming, level)}; !result) {
            return result;
        }
        if (auto result{process_input(previous_input, level)}; !result) {
            return result;
        }

        auto const only_completion{work_.order.size() == 1 &&
                                   work_.order.front().kind() == LoopControl::Completed};
        show_results = completed_frame && only_completion;
        if (run_mode_ == RunMode::ExitWhenReady && phase_ == PresentationPhase::Presenting &&
            !completed_frame && (work_.order.empty() || only_completion)) {
            work_.order.push_back(ApplicationWork::make_ready());
        }
    }
}
auto Application::run_rendered_benchmark(ActiveLevel& level,
                                         simulation_benchmark::BenchmarkOptions const& benchmark,
                                         host::UnrealMessages& incoming,
                                         std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    auto present =
        [&](double seconds,
            std::optional<sim::LevelResult> const& completion) -> std::expected<void, std::string> {
        if (completion) {
            work_.complete_level(*completion);
        }
        for (;;) {
            endpoint_.present_frame({seconds, bridge::level_frame(level.simulation)});
            if (auto result{tick_presentation(incoming)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            if (auto result{consume_level_replies(incoming, level)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            if (auto result{process_input(previous_input, level)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            for (std::size_t index{}; index < work_.order.size(); ++index) {
                auto const item{work_.order[index]};
                if (auto status{check_probe_transition(item)}; !status) {
                    return std::unexpected{errors_.message(status.error())};
                }
                if (item.kind() == LoopControl::Navigate ||
                    item.kind() == LoopControl::CloseSettingsPrompt) {
                    dispatch_level_menu_work(item, level);
                }
            }
            work_.finish_batch();
            if (level.simulation.requested_state() != sim::LevelState::Paused) {
                return {};
            }
            level.simulation.advance(0.0);
            seconds = 0.0;
        }
    };
    auto result{simulation_benchmark::measure_workload(
        benchmark,
        level.source.definition,
        level.simulation,
        memory_,
        simulation_benchmark::FramePresenter::from(present))};
    if (!result) {
        return std::unexpected{
            errors_.add(ApplicationError::TickEngine, std::move(result.error()))};
    }
    if (!simulation_benchmark::write_result(benchmark.output, *result)) {
        return std::unexpected{
            errors_.add(ApplicationError::TickEngine, "Could not write benchmark JSON to stdout")};
    }
    return {};
}
void Application::close_level(ActiveLevel& level, bool show_results, ApplicationResult& result) {
    if (!result) {
        endpoint_.clear();
    }
    auto finalized{capture_exceptions(errors_, [&]() -> ApplicationResult {
        auto& simulation{level.simulation};
        auto completed{work_.take_pending_level_result()};
        if (!completed) {
            completed = simulation.stop_run(run_mode_ == RunMode::Benchmark && result
                                                ? sim::RunEndReason::DurationReached
                                                : sim::RunEndReason::WorldEnd);
        }
        assert(completed);
        finish_level(simulation, *completed, show_results, result);
        return {};
    })};
    if (!finalized) {
        endpoint_.clear();
        errors_.include_failure(result, finalized);
    }
}
void Application::prepare_level_frame(ActiveLevel& level) {
    auto& simulation{level.simulation};
    if (phase_ == PresentationPhase::Initializing) {
        auto const setup{bridge::make_level_presentation_setup(
            level.source.definition, level.source.source_path, level.options)};
        endpoint_.initialize_level(
            {bridge::level_init(setup, simulation), bridge::level_frame(simulation)});
    } else if (phase_ == PresentationPhase::Presenting) {
        if (level.control_context() == levels::ControlContext::Player) {
            simulation.append_player_input(input_.ship_input());
        }

        auto const now{std::chrono::steady_clock::now()};
        auto const seconds{std::min(
            0.1,
            std::chrono::duration<double>{now - std::exchange(level.previous_frame, now)}.count())};
        if (auto result{simulation.advance(seconds)}) {
            work_.complete_level(*result);
        }
        auto const frame{bridge::level_frame(simulation)};
        auto const visual_seconds{
            simulation.state() == sim::LevelState::Running || !frame.events.ticks.empty() ? seconds
                                                                                          : 0.0};
        endpoint_.present_frame({visual_seconds, frame});
    }
}
void Application::finish_level(sim::LevelSim& simulation,
                               sim::LevelResult const& result,
                               bool show_results,
                               ApplicationResult& session_result) {
    auto const completed{bridge::completed_level(simulation, result)};
    auto const score{profiles::make_level_score(completed, profiles::current_timestamp())};
    bool new_best_time{};
    if (run_mode_ != RunMode::Benchmark && score) {
        auto saved{profiles_.append_score_record(*score)};
        if (saved) {
            new_best_time = *saved;
            profile_browser_.invalidate();
        } else {
            auto const error{errors_.add(ApplicationError::SaveScore, std::move(saved.error()))};
            if (session_result) {
                std::println(stderr, "{}", errors_.message(error));
            } else {
                errors_.include_failure(session_result, std::unexpected{error});
            }
        }
    }

    if (phase_ == PresentationPhase::Presenting) {
        phase_ = PresentationPhase::Released;
        if (show_results) {
            menu_.open(MenuScreen::Completion);
        }
        endpoint_.present_menu(menu_.presentation());
        endpoint_.finish_level({completed, new_best_time, show_results});
    }
}
}
