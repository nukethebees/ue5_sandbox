#include "player/application.h"

#include "player/application_errors.h"
#include "player/application_work.h"
#include "player/cli_args.h"
#include "player/engine.h"
#include "player/input/input_system.h"
#include "player/level_controls.h"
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
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/profiling.h>
#include <ioj/system_capabilities.h>

#if defined(IOJ_WITH_TRACY)
#include <sandbox/profiling/process_memory_sampler.h>
#endif
#include <sbx/memory_resource.h>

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
#include <thread>
#include <utility>

namespace ioj {
struct Application::ActiveLevel {
    ActiveLevel(LaunchRequest&& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : arena{data.level_metadata.initial_game_arena_bytes(
                    memory::BumpResource::default_capacity_bytes),
                *sbx::memory::mimalloc_resource()}
        , source{std::move(launch.level)}
        , options{std::move(launch.options)}
        , simulation{std::move(data), arena, &tick_zero_end_result}
        , controls{simulation,
                   options.presentation_mode == levels::PresentationMode::SimulationOnly
                       ? levels::ControlContext::Benchmark
                       : options.control_context,
                   options.launch_mode} {}

    memory::BumpResource arena;
    AvailableLevel source;
    levels::LaunchOptions options;
    sim::LevelSim simulation;
    LevelControls controls;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct Application::PlayState {
    std::optional<ActiveLevel> level;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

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
                         Window window,
                         PlayerSettings settings,
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         std::filesystem::path user_config_directory,
                         std::unique_ptr<levels::authoring::CatalogReadResult> initial_catalog,
                         RunMode run_mode)
    : errors_{errors}
    , window_{std::move(window)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , input_{*window_.sdl_window(), settings_.applied().controls, endpoint_}
    , scripts_directory_{std::move(scripts_directory)}
    , user_config_directory_{std::move(user_config_directory)}
    , initial_catalog_{std::move(initial_catalog)}
    , run_mode_{run_mode} {
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

auto Application::run(std::wstring const& engine_command_line,
                      DirectLevelLaunch const& direct_level,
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
    auto result{capture_exceptions(errors_, [&] { return play(direct_level, incoming, timings); })};
    window_.finish_placement();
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
auto Application::consume_replies(host::UnrealMessages const& incoming,
                                  LevelControls* level,
                                  std::optional<Vector3d>& observer_position) -> ApplicationResult {
    auto const& menu{menu_.presentation()};
    for (auto const handle : incoming.order) {
        auto const index{handle.index};
        using enum host::UnrealMessageKind;
        switch (handle.kind) {
            case ObserverCameraPosition:
                observer_position = incoming.observer_camera_positions[index];
                break;
            case ObserverPick:
#if !IOJ_SHIPPING
                if (level && level->context == levels::ControlContext::Observer) {
                    auto const& ray{incoming.observer_picks[index]};
                    level->pick_observer_entity(ray.origin, ray.direction, ray.tolerance_per_cm);
                    if (level->selected_entity.is_valid()) {
                        std::println("Observer picked {} ID {}",
                                     to_string(level->selected_entity.entity_type()),
                                     level->selected_entity.raw_value());
                    } else {
                        std::println("Observer pick missed");
                    }
                    if (level->selected_entity.is_valid() && diagnostics_available_) {
                        if (auto result{diagnostics_.show_statistics(user_config_directory_)};
                            !result) {
                            std::println(
                                stderr, "Could not open mission statistics: {}", result.error());
                        }
                    }
                }
#endif
                break;
            case MainMenuReady:
                if (phase_ == PresentationPhase::Starting ||
                    phase_ == PresentationPhase::Returning) {
                    phase_ = PresentationPhase::MainMenu;
                }
                break;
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
            case ExitRequested:
                work_.order.push_back(ApplicationWork::make_quit());
                break;
            case Hit:
                if (auto update{menu_.activate(incoming.hits[index].copy(),
                                               settings_.view(),
                                               window_.supported_resolutions())}) {
                    apply_menu(std::move(*update), level);
                }
                break;
            case Action:
                if (level && phase_ == PresentationPhase::Presenting) {
                    handle_action(incoming.actions[index], *level);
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
                            request_navigation(MenuDestination::make_pause_item(event.item), level);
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
                if (!menu.navigation_blocked() &&
                    incoming.with_setting_value(handle, [&](auto value) {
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
            case LevelInitialized: {
                if (!level || (phase_ != PresentationPhase::Initializing &&
                               phase_ != PresentationPhase::AwaitingWorld)) {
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
                auto const mode{level->launch_mode};
                if (mode == levels::LaunchMode::Running) {
                    level->set_simulation_mode(mode);
                } else if (level->context == levels::ControlContext::Player ||
                           level->context == levels::ControlContext::Observer) {
                    handle_action(host::PlayerAction::OpenPause, *level);
                }
                level->previous_frame = std::chrono::steady_clock::now();
                break;
            }
            case MainMenuFailed:
            case CriticalError:
            case PausePresentationFailed:
                return lifecycle_result(handle.kind, errors_);
        }
    }
    return {};
}

void Application::show_error(ApplicationError reason, std::string message) {
    auto const error{errors_.add(reason, std::move(message))};
    endpoint_.show_error(errors_.message(error));
}

auto Application::open_main_menu(PlayState& state, std::string error) -> ApplicationResult {
    if (state.level) {
        menu_.remember_level(state.level->simulation.level_metadata().id.value);
        ApplicationResult result;
        close_level(state, {}, result);
        if (!result) {
            return result;
        }
    }

    menu_.open(MenuScreen::Main, !menu_.presentation().selected_level.empty());
    endpoint_.present_menu(menu_.presentation());
    readiness_deadline_ = std::chrono::steady_clock::now() + readiness_timeout;
    phase_ = PresentationPhase::Returning;
    endpoint_.open_menu(std::move(error));
    return {};
}

/* **************************************** */
// Game loop
/* **************************************** */
auto Application::play(DirectLevelLaunch const& direct_level,
                       host::UnrealMessages& incoming,
                       StartupTimings& timings) -> ApplicationResult {
#if defined(IOJ_WITH_TRACY)
    std::optional<profiling::ProcessMemorySampler> memory_sampler;
    if (direct_level.profiler_wait_seconds > 0.) {
        std::println(stderr, "ioj: profiler-ready");
        std::fflush(stderr);
        auto const deadline{std::chrono::steady_clock::now() +
                            std::chrono::duration<double>{direct_level.profiler_wait_seconds}};
        while (!sim::profiling::is_connected()) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::unexpected{errors_.add(ApplicationError::AwaitReadiness,
                                                   "Timed out waiting for a Tracy connection")};
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
        memory_sampler.emplace();
    }
#endif

    PlayState state;
    timings.mark("Allocate level play state");

    auto result{capture_exceptions(
        errors_, [&] { return run_turns(state, direct_level, incoming, timings); })};
    close_level(state, {}, result);
    return result;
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
auto Application::queue_direct_launch(DirectLevelLaunch const& direct_level) -> ApplicationResult {
    auto const& level_path{direct_level.path};
    auto definition{
        levels::authoring::DefinitionReader::for_level(level_path).read_level_file(level_path)};
    if (!definition) {
        return std::unexpected{errors_.add(ApplicationError::LoadLevel,
                                           levels::format_diagnostics(definition.error()))};
    }
    auto options{direct_level.options};
    if (options.observer_view || definition->camera()) {
        options.control_context = levels::ControlContext::Observer;
    }
    work_.launch({{std::move(*definition), path_to_utf8(level_path)}, options, true});
    return {};
}
auto Application::run_turns(PlayState& state,
                            DirectLevelLaunch const& direct_level,
                            host::UnrealMessages& incoming,
                            StartupTimings& timings) -> ApplicationResult {
    auto previous_input{std::chrono::steady_clock::now()};
    bool startup{true};
    bool direct_launch_pending{!direct_level.path.empty()};
    bool completed_frame{};
    auto const benchmark{direct_level.options.simulated_duration_seconds.has_value()};
    std::uint32_t measured_frames{};
    std::chrono::steady_clock::time_point previous_frame{};
    std::chrono::steady_clock::time_point benchmark_start{};

    for (;;) {
        auto* controls{state.level ? &state.level->controls : nullptr};
        std::optional<Vector3d> observer_position;
        if (auto result{consume_replies(incoming, controls, observer_position)}; !result) {
            return result;
        }

        if (startup || direct_launch_pending) {
            auto const quitting{
                std::ranges::contains(work_.order, LoopControl::Quit, &ApplicationWork::kind)};
            if (!quitting) {
                if (startup) {
                    initial_catalog_.reset();
                    timings.mark("Consume initial engine replies");
                }
                auto result{startup ? start_presentation() : queue_direct_launch(direct_level)};
                if (!result) {
                    return result;
                }
            }
            if (!startup) {
                direct_launch_pending = false;
            }
        }

        if (!startup) {
            if (auto result{process_input(previous_input, controls)}; !result) {
                return result;
            }
        }
        auto const only_completion{work_.order.size() == 1 &&
                                   work_.order.front().kind() == LoopControl::Completed};
        if (!startup && !completed_frame && (work_.order.empty() || only_completion) &&
            run_mode_ == RunMode::ExitWhenReady) {
            if ((state.level && phase_ == PresentationPhase::Presenting) ||
                (!state.level && phase_ == PresentationPhase::MainMenu)) {
                work_.order.push_back(ApplicationWork::make_ready());
            }
        }

        auto const should_exit{dispatch_work(state, completed_frame && only_completion)};
        work_.finish_batch();
        if (!should_exit) {
            return std::unexpected{should_exit.error()};
        }
        if (*should_exit) {
            return {};
        }

        if (auto readiness{check_readiness(state)}; !readiness) {
            return readiness;
        }

        if (startup) {
            timings.mark("Prepare initial menu presentation");
        }
        completed_frame = false;
        window_.queue_activations(endpoint_);
        auto const measure{benchmark && state.level && phase_ == PresentationPhase::Presenting};
        if (measure && measured_frames == 0) {
            benchmark_start = std::chrono::steady_clock::now();
            previous_frame = benchmark_start;
        }
        double simulation_ms{};
        auto engine_start{previous_frame};
        {
#if defined(IOJ_WITH_TRACY)
            ZoneNamedN(rendered_frame, "Rendered gameplay frame", measure);
#endif
            if (state.level) {
                prepare_level_frame(
                    *state.level, observer_position, measure ? &simulation_ms : nullptr);
                completed_frame =
                    phase_ == PresentationPhase::Presenting && work_.has_level_result();
            }

            if (measure) {
                engine_start = std::chrono::steady_clock::now();
            }
#if defined(IOJ_WITH_TRACY)
            ZoneNamedN(engine_tick, "Rendered engine tick", measure);
#endif
            if (auto engine{tick_engine(endpoint_, incoming)}; !engine) {
                auto failure{err<ApplicationResult>(
                    errors_.add(ApplicationError::TickEngine, std::move(engine.error())))};
                include_lifecycle_failures(errors_, failure, incoming);
                return failure;
            }
        }

        if (measure) {
            sim::profiling::mark_frame("Rendered gameplay");
            using Milliseconds = std::chrono::duration<double, std::milli>;
            auto const now{std::chrono::steady_clock::now()};
            auto const ticks{state.level->simulation.clock().get_completed_ticks().value()};
            ++measured_frames;
            std::println(stderr,
                         "Rendered frame {} ticks={} wall_ms={:.3f} sim_ms={:.3f} engine_ms={:.3f}",
                         measured_frames,
                         ticks,
                         Milliseconds{now - previous_frame}.count(),
                         simulation_ms,
                         Milliseconds{now - engine_start}.count());
            previous_frame = now;
            if (completed_frame) {
                auto const completed{work_.take_level_result()};
                ApplicationResult result;
                close_level(state, completed, result);
                if (result && completed.reason == sim::RunEndReason::DurationReached) {
                    std::println(stderr,
                                 "Rendered benchmark complete: {} ticks, {} frames, {:.3f} s",
                                 ticks,
                                 measured_frames,
                                 std::chrono::duration<double>{now - benchmark_start}.count());
                }
                return result;
            }
        }

        if (startup) {
            timings.mark("First Unreal tick");
            timings.report();
            startup = false;
        }
    }
}
auto Application::check_readiness(PlayState& state) -> ApplicationResult {
    switch (phase_) {
        case PresentationPhase::AwaitingWorld:
        case PresentationPhase::Initializing:
        case PresentationPhase::Returning:
            break;
        default:
            return {};
    }
    if (std::chrono::steady_clock::now() < readiness_deadline_) {
        return {};
    }

    if (phase_ == PresentationPhase::Returning) {
        return std::unexpected{
            errors_.add(ApplicationError::PresentMainMenu,
                        "Timed out waiting to return to the main menu. See the game log.")};
    }

    auto const error{errors_.add(ApplicationError::AwaitReadiness,
                                 "Timed out waiting for level readiness. See the game log.")};
    return recover_to_main_menu(state, error);
}
auto Application::recover_to_main_menu(PlayState& state, ErrorHandle error) -> ApplicationResult {
    if (run_mode_ == RunMode::ExitWhenReady) {
        return std::unexpected{error};
    }
    return open_main_menu(state, errors_.message(error));
}
auto Application::dispatch_work(PlayState& state, bool dispatch_completion)
    -> std::expected<bool, ErrorHandle> {
    // A handler can append work to this batch.
    for (std::size_t i{}; i < work_.order.size(); ++i) {
        auto const item{work_.order[i]};
        ApplicationResult result;
        switch (item.kind()) {
            case LoopControl::CloseSettingsPrompt: {
                if (menu_.presentation().transaction != SettingsTransaction::Closing) {
                    break;
                }
                present_menu(menu_.close_settings_prompt(item.close_settings_prompt()));
                break;
            }
            case LoopControl::Navigate:
                navigate_to(item.navigate(), state.level ? &state.level->controls : nullptr);
                break;
            case LoopControl::Launch: {
                auto request{std::move(work_.launches[item.launch().value()])};
                close_level(state, {}, result);
                if (result) {
                    available_levels_.clear();
                    result = start_level(state, std::move(request));
                }
                break;
            }
            case LoopControl::ReturnToMainMenu:
                if (run_mode_ == RunMode::ExitWhenReady) {
                    return std::unexpected{errors_.add(ApplicationError::AwaitReadiness,
                                                       "Level startup was cancelled")};
                }
                result = open_main_menu(state);
                break;
            case LoopControl::RecoverToMainMenu:
                result = recover_to_main_menu(state, item.recover_to_main_menu());
                break;
            case LoopControl::Completed:
                if (dispatch_completion) {
                    assert(state.level);
                    close_level(state, work_.take_level_result(), result);
                }
                break;
            case LoopControl::Ready:
                if (state.level) {
                    std::println("Ready: {}", state.level->source.source_path);
                } else {
                    std::println("Ready: MainMenu");
                }
                return true;
            case LoopControl::Quit:
                if (run_mode_ == RunMode::ExitWhenReady) {
                    return std::unexpected{errors_.add(ApplicationError::AwaitReadiness,
                                                       "Engine exited before readiness")};
                }
                return true;
        }

        if (!result) {
            return std::unexpected{result.error()};
        }
    }
    return false;
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
auto Application::start_level(PlayState& state, LaunchRequest request) -> ApplicationResult {
    auto const launch_failure =
        [this, direct = request.direct](std::string message) -> ApplicationResult {
        auto const error{errors_.add(ApplicationError::InitializeLevel, std::move(message))};
        if (direct) {
            return std::unexpected{error};
        }
        work_.recover_to_main_menu(error);
        return {};
    };
    auto& options{request.options};
    if (settings_.application().start_levels_paused() &&
        !(request.direct && request.options.simulated_duration_seconds)) {
        options.launch_mode = levels::LaunchMode::Paused;
    }

    sim::LevelRunTiming const timing{
        .time_scale = options.requested_time_scale.transform(
            [](auto value) { return PositiveFinite<double>::make(value.get()); }),
        .duration = options.simulated_duration_seconds.transform(
            [](auto value) { return Duration::make(value); }),
    };
    auto const& definition{request.level.definition};
    auto const participation{options.observer_view ? sim::PlayerParticipation::Omit
                                                   : sim::PlayerParticipation::Include};
    auto built{sim::make_level_simulation_init_data(
        definition, {}, definition.settings(), timing, participation)};
    if (!built) {
        std::string errors;
        for (auto const& message : built.error()) {
            errors.append(message).push_back('\n');
        }

        return launch_failure(std::move(errors));
    }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        std::optional<sim::LevelResult> tick_zero_end_result;
        state.level.emplace(std::move(request), std::move(*built), tick_zero_end_result);
        if (tick_zero_end_result) {
            work_.complete_level(*tick_zero_end_result);
        }
    } catch (std::exception const& error) {
        return launch_failure(error.what());
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    menu_.open(MenuScreen::Closed);
    endpoint_.present_menu(menu_.presentation());
    readiness_deadline_ = std::chrono::steady_clock::now() + readiness_timeout;
    phase_ = PresentationPhase::AwaitingWorld;
    endpoint_.open_level();
#if !IOJ_SHIPPING
    diagnostics_available_ =
        run_mode_ == RunMode::Play && !state.level->options.simulated_duration_seconds &&
        settings_.launch_display_mode() != LaunchDisplayMode::Headless &&
        state.level->options.presentation_mode != levels::PresentationMode::SimulationOnly;
    if (diagnostics_available_ && show_diagnostics_on_launch_) {
        show_diagnostics(false);
    }
#endif
    return {};
}
void Application::close_level(PlayState& state,
                              std::optional<sim::LevelResult> completed,
                              ApplicationResult& result) {
    if (!state.level) {
        return;
    }
#if !IOJ_SHIPPING
    if (diagnostics_available_) {
        show_diagnostics_on_launch_ = diagnostics_.visible();
        diagnostics_.hide();
        diagnostics_available_ = false;
    }
#endif
    if (!result) {
        endpoint_.clear();
    }
    auto finalized{capture_exceptions(errors_, [&]() -> ApplicationResult {
        auto& simulation{state.level->simulation};
        auto const show_results{completed.has_value()};
        if (!completed) {
            completed = work_.take_pending_level_result();
        }
        if (!completed) {
            completed = simulation.stop_run(sim::RunEndReason::WorldEnd);
        }
        assert(completed);
        finish_level(simulation, *completed, show_results, result);
        return {};
    })};
    if (!finalized) {
        endpoint_.clear();
        errors_.include_failure(result, finalized);
    }
    state.level.reset();
}
void Application::prepare_level_frame(ActiveLevel& level,
                                      [[maybe_unused]] std::optional<Vector3d> observer_position,
                                      double* simulation_ms) {
    auto& simulation{level.simulation};
    if (phase_ == PresentationPhase::Initializing) {
        auto setup{bridge::make_level_presentation_setup(
            level.source.definition, level.source.source_path, level.options)};
        setup.video_options = settings_.applied().video.bit_options;
        endpoint_.initialize_level(
            {bridge::level_init(setup, simulation), bridge::level_frame(simulation)});
    } else if (phase_ == PresentationPhase::Presenting) {
#if !IOJ_SHIPPING
        if (level.controls.context == levels::ControlContext::Observer &&
            endpoint_.has_left_press()) {
            level.controls.capture_observer_pick_bounds();
        }
#endif
        simulation.append_player_input(input_.ship_input());
        auto const now{std::chrono::steady_clock::now()};
        auto const seconds{std::min(
            0.1,
            std::chrono::duration<double>{now - std::exchange(level.controls.previous_frame, now)}
                .count())};
        if (auto result{simulation.advance(seconds)}) {
            work_.complete_level(*result);
        }
        if (simulation_ms) {
            *simulation_ms =
                std::chrono::duration<double, std::milli>{std::chrono::steady_clock::now() - now}
                    .count();
        }
        auto const frame{bridge::level_frame(simulation)};
        auto const visual_seconds{
            simulation.state() == sim::LevelState::Running || !frame.events.ticks.empty() ? seconds
                                                                                          : 0.0};
        endpoint_.present_frame({visual_seconds, frame});
#if !IOJ_SHIPPING
        if (diagnostics_available_) {
            diagnostics_.draw(simulation,
                              level.source.definition.settings(),
                              observer_position,
                              level.controls.selected_entity);
        }
#endif
    }
}
#if !IOJ_SHIPPING
void Application::show_diagnostics(bool const focus) {
    if (auto result{diagnostics_.show(user_config_directory_, focus)}; !result) {
        std::println(stderr, "Could not open mission diagnostics: {}", result.error());
    }
}
#endif
void Application::finish_level(sim::LevelSim& simulation,
                               sim::LevelResult const& result,
                               bool show_results,
                               ApplicationResult& play_result) {
    auto const completed{bridge::completed_level(simulation, result)};
    auto const score{profiles::make_level_score(completed, profiles::current_timestamp())};
    bool new_best_time{};
    if (score) {
        auto saved{profiles_.append_score_record(*score)};
        if (saved) {
            new_best_time = *saved;
            profile_browser_.invalidate();
        } else {
            auto const error{errors_.add(ApplicationError::SaveScore, std::move(saved.error()))};
            if (play_result) {
                std::println(stderr, "{}", errors_.message(error));
            } else {
                errors_.include_failure(play_result, std::unexpected{error});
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
