#include "app/application.h"

#include "app/active_level.h"
#include "app/application_command.h"
#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/input/input_system.h"
#include "app/level_editor.h"
#include "app/menu_ui.h"
#include "app/native_endpoint.h"
#include "app/run_mode.h"
#include "app/startup_timings.h"
#include "app/window.h"
#include <ioj/bridge/level_catalog.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/bridge/level_score.h>
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/host/messages.h>
#include <ioj/input/input_command.h>
#include <ioj/input/observer_speed.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/paths.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/profiles/create_profile_result.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/profiling/scope.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>

#include <sandbox/simulation_benchmark/benchmark_runner.hpp>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

using simulation_benchmark::FramePresenter;

template <class Callback>
auto frame_presenter(Callback& callback) -> FramePresenter {
    return {&callback, [](void* context, double seconds) -> FramePresenter::Result {
                return (*static_cast<Callback*>(context))(seconds);
            }};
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
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         RunMode run_mode)
    : errors_{errors}
    , memory_{memory}
    , window_{std::move(window)}
    , sources_{std::move(sources)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , endpoint_{memory_}
    , input_{*window_.sdl_window(),
             settings_.applied().controls,
             settings_.application().observer,
             memory_}
    , scripts_directory_{std::move(scripts_directory)}
    , level_definitions_{&memory_}
    , level_sources_{&memory_}
    , run_mode_{run_mode} {
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

auto Application::run(std::wstring const& engine_command_line,
                      CliArgs const& args,
                      StartupTimings& timings) -> ApplicationResult {
    if (run_mode_ == RunMode::Play &&
        settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        audio_.initialize();
        timings.mark("Initialize audio");
    }

    endpoint_.clear();
    host::UnrealMessages incoming{};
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
// Game loop
/* **************************************** */
auto Application::run_application_session(CliArgs const& args,
                                          host::UnrealMessages& incoming,
                                          StartupTimings& timings) -> ApplicationResult {
    auto previous_input{std::chrono::steady_clock::now()};
    for (auto const handle : incoming.order) {
        if (auto result{consume_reply(incoming, handle)}; !result) {
            return result;
        }
    }
    timings.mark("Consume initial engine replies");
    if (work_.order.empty()) {
        menu_.open(args.command == CliCommand::MainMenu ? MenuScreen::Main : MenuScreen::Closed);
        if (auto result{start_presentation()}; !result) {
            return result;
        }
        window_.queue_activations(endpoint_);
        if (auto result{tick_presentation(incoming)}; !result) {
            return result;
        }
        timings.mark("First Unreal tick");
        timings.report();
        for (auto const handle : incoming.order) {
            if (auto result{consume_reply(incoming, handle)}; !result) {
                return result;
            }
        }
        if (work_.order.empty() && args.command != CliCommand::MainMenu) {
            if (auto result{queue_direct_launch(args)}; !result) {
                return result;
            }
        }
    }

    std::uint32_t next_work{};
    while (next_work < work_.order.size() || menu_.screen() == MenuScreen::Main) {
        if (next_work == work_.order.size()) {
            work_.finish_batch();
            next_work = 0;

            auto result{menu_.page() == MainMenuItem::LevelEditor
                            ? run_level_editor(incoming, previous_input)
                            : run_main_menu(incoming, previous_input)};
            if (!result) {
                return result;
            }
        }

        auto const item{work_.order[next_work++]};
        if (auto result{check_probe_transition(item)}; !result) {
            return result;
        }
        switch (item.kind()) {
            case LoopControl::Launch: {
                auto const request{work_.launches[item.launch().value()]};
                if (args.command == CliCommand::Benchmark) {
                    return run_level_session(
                        request, &args.benchmark, incoming, next_work, previous_input);
                }
                if (auto result{
                        run_level_session(request, nullptr, incoming, next_work, previous_input)};
                    !result) {
                    return result;
                }
                break;
            }
            case LoopControl::RecoverToMainMenu:
                return std::unexpected{item.recover_to_main_menu()};
            case LoopControl::ReturnToMainMenu:
                if (next_work == work_.order.size() &&
                    settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
                    menu_.open(MenuScreen::Main);
                }
                break;
            case LoopControl::Quit:
            case LoopControl::Ready:
                return {};
            case LoopControl::CloseSettingsPrompt:
            case LoopControl::Navigate:
                dispatch_menu_work(item);
                break;
        }
    }
    return {};
}

auto Application::start_presentation() -> ApplicationResult {
    if (phase_ != PresentationPhase::Initializing) {
        return std::unexpected{
            errors_.add(ApplicationError::InitializeLevel,
                        "Unreal did not initialize a playable world. See the game log.")};
    }

    endpoint_.apply_settings(
        {host::PreferenceOperation::Startup, settings_.view().applied_values.video});
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        if (auto result{window_.show(settings_, endpoint_)}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::ConfigureWindow, std::move(result.error()))};
        }
    }
    return {};
}

auto Application::run_main_menu(host::UnrealMessages& incoming,
                                std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    while (work_.order.empty()) {
        if (auto result{process_input(previous_input)}; !result) {
            return result;
        }
        if (!work_.order.empty()) {
            break;
        }

        if (auto result{present_menu_frame(incoming)}; !result) {
            return result;
        }
    }

    return {};
}

auto Application::run_level_editor(host::UnrealMessages& incoming,
                                   std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    LevelEditor editor;
    while (work_.order.empty()) {
        auto input_result{process_input(
            previous_input,
            menu_route(),
            [](host::PlayerAction) {},
            [&](double seconds) {
                if (work_.order.empty()) {
                    editor.advance(seconds);
                }
            })};
        if (!input_result) {
            return input_result;
        }
        if (!work_.order.empty()) {
            break;
        }

        if (auto result{present_menu_frame(incoming)}; !result) {
            return result;
        }
    }

    return {};
}

auto Application::present_menu_frame(host::UnrealMessages& incoming) -> ApplicationResult {
    if (auto result{tick_presentation(incoming)}; !result) {
        return result;
    }

    for (auto const handle : incoming.order) {
        if (auto result{consume_reply(incoming, handle)}; !result) {
            return result;
        }
    }

    return {};
}

auto Application::queue_direct_launch(CliArgs const& args) -> ApplicationResult {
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
    auto const count{level_definitions_.size() + 1};
    if (count > LevelIndex::invalid) {
        return std::unexpected{
            errors_.add(ApplicationError::LoadLevel, "Too many loaded levels (maximum 65535).")};
    }
    level_definitions_.reserve(count);
    level_sources_.reserve(count);
    auto const handle{append_level(std::move(*definition), source)};
    work_.launch({handle, options, true});
    return {};
}

auto Application::tick_presentation(host::UnrealMessages& incoming) -> ApplicationResult {
    IOJ_PROFILE_SCOPE("Application::tick_presentation");
    ImDrawData* frame{};
    if (run_mode_ == RunMode::Play &&
        settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        auto const screen{menu_.screen()};
        ScreenResolution size{};
        float pixel_density{1.f};
        if (screen == MenuScreen::Main || screen == MenuScreen::Pause) {
            auto* const window{window_.sdl_window()};
            if (!SDL_GetWindowSizeInPixels(window, &size.width, &size.height)) {
                return std::unexpected{
                    errors_.add(ApplicationError::SynchronizeViewport, SDL_GetError())};
            }
            pixel_density = SDL_GetWindowPixelDensity(window);
        }

        auto const menu_frame{menu_ui_.draw(menu_, size, input_.events(), pixel_density, work_)};
        if (menu_frame.event == MenuUiEvent::ButtonPressed) {
            audio_.play_button_pressed(settings_.applied().audio);
        }
        frame = menu_frame.draw_data;
    }
    if (auto engine{tick_engine(endpoint_, frame, incoming)}; !engine) {
        auto failure{err<ApplicationResult>(
            errors_.add(ApplicationError::TickEngine, std::move(engine.error())))};
        include_lifecycle_failures(errors_, failure, incoming);
        return failure;
    }
    return {};
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
auto Application::run_level_session(LaunchRequest request,
                                    simulation_benchmark::BenchmarkOptions const* benchmark,
                                    host::UnrealMessages& incoming,
                                    std::uint32_t& next_work,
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
    auto index{resolve_level(request.level_handle)};
    if (!index) {
        return launch_failure(std::move(index.error()));
    }
    auto const& definition{level_definitions()[index->value()]};
    auto const& options{request.options};
    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
        .duration = options.simulated_duration,
    };
    auto built{sim::make_level_simulation_init_data(
        definition, sim::LevelSimInitData{memory_}, timing, memory_)};
    if (!built) {
        std::string errors;
        for (auto const& message : built.error()) {
            errors.append(message).push_back('\n');
        }

        return launch_failure(std::move(errors));
    }

    ApplicationResult result;
    auto const constructed{capture_exceptions(errors_, [&]() -> ApplicationResult {
        std::optional<sim::LevelResult> level_result;
        ActiveLevel level{memory_, request, std::move(*built), level_result};
        result = capture_exceptions(errors_, [&]() -> ApplicationResult {
            menu_.begin_level();
            return run_level_turns(level,
                                   level_result,
                                   level_sources_[index->value()],
                                   request.direct,
                                   benchmark,
                                   incoming,
                                   next_work,
                                   previous_input);
        });
        close_level(level, level_result, result);
        return {};
    })};
    if (!constructed) {
        return launch_failure(errors_.message(constructed.error()));
    }
    return result;
}

auto Application::run_level_turns(ActiveLevel& level,
                                  std::optional<sim::LevelResult>& level_result,
                                  s7::S7FileIndex source,
                                  bool direct,
                                  simulation_benchmark::BenchmarkOptions const* benchmark,
                                  host::UnrealMessages& incoming,
                                  std::uint32_t& next_work,
                                  std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    constexpr std::chrono::minutes readiness_timeout{2};
    auto const readiness_deadline{std::chrono::steady_clock::now() + readiness_timeout};
    if (phase_ != PresentationPhase::Initializing) {
        phase_ = PresentationPhase::AwaitingWorld;
        endpoint_.open_level();
    }

    auto const source_path{path_to_utf8(sources_.path(source))};
    for (;;) {
        auto index{resolve_level(level.level_handle)};
        if (!index) {
            auto const error{errors_.add(ApplicationError::LoadLevel, std::move(index.error()))};
            if (direct) {
                return std::unexpected{error};
            }
            work_.recover_to_main_menu(error);
            return {};
        }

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
                case LoopControl::ReturnToMainMenu:
                case LoopControl::RecoverToMainMenu:
                    menu_.remember_level(level.simulation.level_metadata().id.value);
                    return {};
                case LoopControl::Ready:
                    std::println("Ready: {}", source_path);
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
            std::chrono::steady_clock::now() >= readiness_deadline) {
            work_.recover_to_main_menu(
                errors_.add(ApplicationError::AwaitReadiness,
                            "Timed out waiting for level readiness. See the game log."));
            continue;
        }

        if (benchmark && phase_ == PresentationPhase::Presenting) {
            return run_rendered_benchmark(
                level, level_definitions()[index->value()], *benchmark, incoming, previous_input);
        }
        IOJ_PROFILE_SCOPE("Application::run_level_turns::frame");
        window_.queue_activations(endpoint_);
        prepare_level_frame(level, level_result, *index, source_path);
        auto const final_frame{phase_ == PresentationPhase::Presenting && level_result};
        if (auto result{tick_presentation(incoming)}; !result) {
            return result;
        }
        if (auto result{consume_level_replies(incoming, level)}; !result) {
            return result;
        }
        if (auto result{process_input(previous_input, level)}; !result) {
            return result;
        }

        if (final_frame) {
            return {};
        }

        if (run_mode_ == RunMode::ExitWhenReady && phase_ == PresentationPhase::Presenting &&
            !level_result && work_.order.empty()) {
            work_.order.push_back(ApplicationCommand::make_ready());
        }
    }
}

auto Application::run_rendered_benchmark(ActiveLevel& level,
                                         levels::LevelDefinition const& definition,
                                         simulation_benchmark::BenchmarkOptions const& benchmark,
                                         host::UnrealMessages& incoming,
                                         std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    auto present = [&](double seconds) -> std::expected<void, std::string> {
        for (;;) {
            auto frame{bridge::level_frame(level.simulation, level.frame_storage)};
            level.presentation.update(level.simulation.clock(), seconds, frame);
            endpoint_.present_frame({seconds, frame});
            if (auto result{tick_presentation(incoming)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            if (auto result{consume_level_replies(incoming, level)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            if (auto result{process_input(previous_input, level)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            for (std::uint32_t index{}; index < work_.order.size(); ++index) {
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
        benchmark, definition, level.simulation, memory_, frame_presenter(present))};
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

void Application::close_level(ActiveLevel& level,
                              std::optional<sim::LevelResult>& level_result,
                              ApplicationResult& result) {
    if (!result) {
        endpoint_.clear();
    }

    auto finalized{capture_exceptions(errors_, [&]() -> ApplicationResult {
        auto& simulation{level.simulation};
        auto const benchmark{run_mode_ == RunMode::Benchmark};
        if (!level_result && simulation.state() != sim::LevelState::Stopped) {
            level_result =
                simulation.stop_run(benchmark && result ? sim::RunOutcome::make_finished()
                                                        : sim::RunOutcome::make_quit());
        }

        assert(benchmark || level_result);
        auto const score{benchmark ? std::nullopt
                                   : bridge::make_level_score(simulation, *level_result)};
        if (score) {
            auto saved{profiles_.append_score_record(*score)};
            if (saved) {
                profile_browser_.invalidate();
            } else {
                auto const error{
                    errors_.add(ApplicationError::SaveScore, std::move(saved.error()))};
                if (result) {
                    std::println(stderr, "{}", errors_.message(error));
                } else {
                    errors_.include_failure(result, std::unexpected{error});
                }
            }
        }

        if (phase_ == PresentationPhase::Presenting) {
            phase_ = PresentationPhase::Released;
            endpoint_.finish_level();
        }

        return {};
    })};
    if (!finalized) {
        endpoint_.clear();
        errors_.include_failure(result, finalized);
    }
}

void Application::prepare_level_frame(ActiveLevel& level,
                                      std::optional<sim::LevelResult>& level_result,
                                      LevelIndex index,
                                      std::string_view source_path) {
    auto& simulation{level.simulation};
    if (phase_ == PresentationPhase::Initializing) {
        auto const& definition{level_definitions()[index.value()]};
        auto const setup{
            bridge::make_level_presentation_setup(definition, source_path, level.options)};
        auto init{bridge::level_init(setup, simulation)};
        auto frame{bridge::level_frame(simulation, level.frame_storage)};
        level.presentation.initialize(definition,
                                      level.options,
                                      simulation.clock(),
                                      initial_observer_speed(settings_.application().observer),
                                      init,
                                      frame);
        endpoint_.initialize_level({init, frame});
    } else if (phase_ == PresentationPhase::Presenting) {
        if (level.control_context() == levels::ControlContext::Player) {
            simulation.append_player_input(input_.ship_input());
        }

        auto const now{std::chrono::steady_clock::now()};
        auto const seconds{std::min(
            0.1,
            std::chrono::duration<double>{now - std::exchange(level.previous_frame, now)}.count())};
        if (!level_result) {
            level_result = simulation.advance(seconds);
        }

        auto frame{bridge::level_frame(simulation, level.frame_storage)};
        auto const visual_seconds{
            simulation.state() == sim::LevelState::Running || !frame.events.ticks.empty() ? seconds
                                                                                          : 0.0};
        level.presentation.update(simulation.clock(), visual_seconds, frame);
        endpoint_.present_frame({visual_seconds, frame});
    }
}

/* **************************************** */
// Endpoint replies and work dispatch
/* **************************************** */
auto Application::consume_reply(host::UnrealMessages const& incoming,
                                host::UnrealMessageHandle handle) -> ApplicationResult {
    auto const index{handle.index};
    using enum host::UnrealMessageKind;
    switch (handle.kind) {
        case LevelWorldReady:
            phase_ = PresentationPhase::Initializing;
            break;
        case LevelWorldReleased:
            phase_ = PresentationPhase::Released;
            break;
        case LevelInitialized:
            return std::unexpected{errors_.add(ApplicationError::InitializeLevel,
                                               std::string{incoming.level_results[index]})};
        case ExitRequested:
            work_.order.push_back(ApplicationCommand::make_quit());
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
                finish_preferences(GameSettingCategory::Video, reply);
            }
            break;
        }
        case CriticalError:
            return lifecycle_result(handle.kind, errors_);
    }
    return {};
}

auto Application::consume_level_replies(host::UnrealMessages const& incoming, ActiveLevel& level)
    -> ApplicationResult {
    IOJ_PROFILE_SCOPE("Application::consume_level_replies");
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
                    settings_.application().start_levels_paused) {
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

auto Application::check_probe_transition(ApplicationCommand item) -> ApplicationResult {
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

void Application::dispatch_menu_work(ApplicationCommand item) {
    if (item.kind() == LoopControl::Navigate) {
        dispatch_navigation(item.navigate());
    } else {
        assert(item.kind() == LoopControl::CloseSettingsPrompt);
        if (menu_.transaction() == SettingsTransaction::Closing) {
            menu_.close_settings_prompt(item.close_settings_prompt());
        }
    }
}

void Application::dispatch_level_menu_work(ApplicationCommand item, ActiveLevel& level) {
    if (item.kind() == LoopControl::Navigate &&
        item.navigate() == MenuDestination::make_pause_item(host::PauseMenuItem::Resume)) {
        if (phase_ == PresentationPhase::Presenting && menu_.screen() == MenuScreen::Pause) {
            resume_from_pause(level);
        }
        return;
    }
    dispatch_menu_work(item);
}

/* **************************************** */
// Viewport
/* **************************************** */
auto Application::finish_viewport(host::ViewportResult result) -> ApplicationResult {
    using enum host::ViewportOperation;
    constexpr auto mismatch{"Slate or Unreal viewport differs from the host client area"};
    switch (result.operation) {
        case Show:
        case Resize:
            if (!result.synchronized) {
                return std::unexpected{
                    errors_.add(ApplicationError::SynchronizeViewport, mismatch)};
            }
            break;
        case Preview:
            if (!result.synchronized) {
                show_error(ApplicationError::SynchronizeViewport, mismatch);
                menu_.set_transaction(SettingsTransaction::Editing);
                revert_display(host::ViewportOperation::Rollback);
                break;
            }
            menu_.restart_display_deadline();
            menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
            break;
        case Revert:
        case Rollback:
            if (result.synchronized) {
                window_.finish_revert();
                if (result.operation == Revert) {
                    menu_.settings_draft().cancel();
                }
                menu_.set_transaction(SettingsTransaction::Editing);
            } else {
                show_error(ApplicationError::SynchronizeViewport, mismatch);
                menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
                menu_.restart_display_deadline();
            }
            break;
    }
    return {};
}

auto Application::synchronize_resize() -> ApplicationResult {
    if (auto result{window_.synchronize_resize(settings_, endpoint_)}; !result) {
        return std::unexpected{
            errors_.add(ApplicationError::SynchronizeViewport, std::move(result.error()))};
    }
    if (!window_.has_preview()) {
        auto const& video{settings_.applied().video};
        menu_.settings_draft().set_running_display({video.window_mode, video.resolution});
    }
    return {};
}

/* **************************************** */
// Input and menu navigation
/* **************************************** */
auto Application::process_input(std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    return process_input(previous_input, menu_route(), [](host::PlayerAction) {}, [](double) {});
}

auto Application::process_input(std::chrono::steady_clock::time_point& previous_input,
                                ActiveLevel& level) -> ApplicationResult {
    IOJ_PROFILE_SCOPE("Application::process_input");
    auto const route{level_route(level)};
    return process_input(
        previous_input,
        route,
        [&](host::PlayerAction action) {
            if (phase_ == PresentationPhase::Presenting) {
                handle_action(action, level);
            }
        },
        [&](double const seconds) {
            if (route.context == InputContext::Observer &&
                level_route(level).context == InputContext::Observer) {
                level.presentation.advance_camera(input_.observer_input(), seconds);
            }
        });
}

auto Application::process_input(std::chrono::steady_clock::time_point& previous_input,
                                InputRoute route,
                                auto on_action,
                                auto on_routed_input) -> ApplicationResult {
    auto const now{std::chrono::steady_clock::now()};
    auto const seconds{std::min(
        0.1, std::chrono::duration<double>{now - std::exchange(previous_input, now)}.count())};
    auto const window{input_.poll()};
    window_.queue_activations(endpoint_);
    if (window.close_requested()) {
        work_.order.clear();
        work_.order.push_back(ApplicationCommand::make_quit());
        return {};
    }

    if (menu_.transaction() == SettingsTransaction::ConfirmDisplay &&
        now >= menu_.display_deadline()) {
        revert_display(host::ViewportOperation::Revert);
    }

    if (window.display_changed() && menu_.screen() == MenuScreen::Main &&
        menu_.page() == MainMenuItem::Video) {
        if (auto result{window_.refresh_resolutions()}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::SynchronizeViewport, std::move(result.error()))};
        }
    }
    if (window.viewport_changed()) {
        if (auto result{synchronize_resize()}; !result) {
            return result;
        }
    }

    input_.synchronize(route, menu_.input_mode());
    input_.map_pending_events();
    input_.repeat_navigation(seconds);

    for (std::size_t i{}; i < input_.commands().size(); ++i) {
        auto const command{input_.commands()[i]};
        if (menu_.screen() == MenuScreen::Main &&
            command.kind() != InputCommandKind::ToggleFullscreen) {
            continue;
        }
        switch (command.kind()) {
            case InputCommandKind::ToggleFullscreen: {
                if (settings_.launch_display_mode() == LaunchDisplayMode::Headless ||
                    menu_.transaction() != SettingsTransaction::Editing || window_.has_preview() ||
                    menu_.settings_draft().has_display_edits()) {
                    break;
                }
                if (auto result{window_.toggle_fullscreen()}; !result) {
                    show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
                    break;
                }
                if (auto result{synchronize_resize()}; !result) {
                    return result;
                }
                break;
            }
            case InputCommandKind::Action:
                on_action(command.action());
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

    on_routed_input(seconds);
    return {};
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
    } else if (auto update{
                   menu_.navigate(navigation, settings_.view(), window_.supported_resolutions())}) {
        apply_menu(std::move(*update));
    }
}

auto Application::menu_route() const -> InputRoute {
    return {InputContext::Menu, menu_.screen() == MenuScreen::Pause && !menu_.navigation_blocked()};
}

auto Application::level_route(ActiveLevel const& level) const -> InputRoute {
    if (menu_.screen() != MenuScreen::Closed || phase_ != PresentationPhase::Presenting) {
        return menu_route();
    }

    switch (level.control_context()) {
        case levels::ControlContext::Observer:
            return {InputContext::Observer};
        case levels::ControlContext::Benchmark:
            return {InputContext::Benchmark};
        case levels::ControlContext::Player: {
            auto const* ship{level.simulation.player_ship_simulation()};
            if (ship && ship->is_alive(level.simulation.entity_tables())) {
                return {InputContext::Gameplay};
            }
            break;
        }
        case levels::ControlContext::None:
            break;
    }
    return menu_route();
}

void Application::handle_action(host::PlayerAction action, ActiveLevel& level) {
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            open_pause(level);
            break;
        case RequestResume:
            if (menu_.screen() == MenuScreen::Pause && !menu_.navigation_blocked()) {
                request_navigation(MenuDestination::make_pause_item(host::PauseMenuItem::Resume));
            }
            break;
        case BenchmarkNext:
            menu_.next_benchmark_action();
            break;
        case BenchmarkActivate:
            handle_action(menu_.selected_benchmark_action() == host::BenchmarkAction::End
                              ? EndBenchmark
                              : ToggleBenchmark,
                          level);
            break;
        case ToggleBenchmark:
            if (level.simulation.requested_state() == sim::LevelState::Running) {
                level.simulation.pause();
            } else {
                level.resume();
            }
            break;
        case EndBenchmark:
            work_.order.push_back(ApplicationCommand::make_return_to_main_menu());
            break;
    }
}

void Application::open_pause(ActiveLevel& level) {
    if (menu_.screen() != MenuScreen::Closed ||
        level.simulation.state() == sim::LevelState::Stopped) {
        return;
    }

    menu_.open(MenuScreen::Pause);
    if (level.simulation.requested_state() == sim::LevelState::Running) {
        level.simulation.pause();
    }
}

void Application::request_navigation(MenuDestination destination) {
    if (menu_.confirm_navigation(destination)) {
        return;
    }

    work_.order.push_back(ApplicationCommand::make_navigate(destination));
}

void Application::dispatch_navigation(MenuDestination destination) {
    auto const screen{menu_.screen()};
    switch (destination.kind()) {
        case MenuDestinationKind::None:
            return;
        case MenuDestinationKind::Page:
            if (screen == MenuScreen::Main) {
                open_menu_page(destination.page());
            }
            return;
        case MenuDestinationKind::PauseItem:
            if (screen != MenuScreen::Pause) {
                return;
            }
            break;
    }

    using enum host::PauseMenuItem;
    auto const item{destination.pause_item()};
    switch (item) {
        case Resume:
            return;
        case Controls:
        case Audio:
            menu_.select_page(item == Audio ? MainMenuItem::Audio : MainMenuItem::Controls);
            menu_.select(menu_.primary_target(settings_.view()));
            break;
        case LevelSelect:
            work_.order.push_back(ApplicationCommand::make_return_to_main_menu());
            return;
        case Quit:
            work_.order.push_back(ApplicationCommand::make_quit());
            return;
    }
}

void Application::open_menu_page(MainMenuItem page) {
    if (page == MainMenuItem::Quit) {
        work_.order.push_back(ApplicationCommand::make_quit());
        return;
    }

    menu_.select_page(page);
}

void Application::resume_from_pause(ActiveLevel& level) {
    level.resume();
    menu_.open(MenuScreen::Closed);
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
            work_.order.push_back(ApplicationCommand::make_return_to_main_menu());
            break;
        case Launch: {
            auto const definitions{level_definitions()};
            auto const& selected_level{menu_.selected_level()};
            auto const entry{
                std::ranges::find_if(definitions, [&selected_level](auto const& candidate) {
                    return candidate.metadata().id.value == selected_level;
                })};
            auto const options{menu_.launch_options()};
            if (!options) {
                return;
            }
            if (entry == definitions.end()) {
                work_.recover_to_main_menu(errors_.add(
                    ApplicationError::LoadLevel, "The selected level is no longer available."));
                return;
            }
            auto const index{static_cast<std::uint16_t>(entry - definitions.begin())};
            work_.launch({LevelHandle{index, level_generation_}, *options});
            break;
        }
        case Save:
        case Apply:
        case KeepDisplay:
            apply_preferences();
            break;
        case RevertDisplay:
            revert_display(host::ViewportOperation::Revert);
            break;
        case Stay:
        case Discard:
            work_.close_settings_prompt(menu_,
                                        target.control() == Discard ? SettingsPromptResult::Discard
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
// Preferences and display confirmation
/* **************************************** */
void Application::apply_preferences() {
    auto& draft{menu_.settings_draft()};
    auto const category{settings_category(menu_.page())};
    auto const transaction{menu_.transaction()};
    if (!category || transaction == SettingsTransaction::Saving || !draft.is_dirty()) {
        return;
    }
    auto const& values{draft.pending()};
    if (transaction != SettingsTransaction::ConfirmDisplay &&
        *category == GameSettingCategory::Video && draft.has_display_edits()) {
        auto result{
            window_.preview({values.video.window_mode, values.video.resolution}, endpoint_)};
        if (!result) {
            show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
            menu_.set_transaction(SettingsTransaction::Editing);
            if (window_.has_preview()) {
                revert_display(host::ViewportOperation::Rollback);
            }
        } else {
            menu_.set_transaction(SettingsTransaction::Saving);
        }
        return;
    }
    menu_.set_transaction(SettingsTransaction::Saving);
    if (*category == GameSettingCategory::Video) {
        endpoint_.apply_settings({host::PreferenceOperation::Save, values.video});
        return;
    }
    finish_preferences(*category, {host::PreferenceOperation::Save, {}});
}

void Application::revert_display(host::ViewportOperation operation) {
    auto result{window_.revert_preview(endpoint_, operation)};
    if (result) {
        menu_.set_transaction(SettingsTransaction::Saving);
    } else {
        show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
        menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
        menu_.restart_display_deadline();
    }
}

void Application::finish_preferences(GameSettingCategory category,
                                     host::SettingsAppliedView reply) {
    auto& draft{menu_.settings_draft()};
    if (reply.operation == host::PreferenceOperation::Restore) {
        if (!reply.error.empty()) {
            show_error(ApplicationError::ApplySettings, std::string{reply.error});
        }
        return;
    }
    auto const& values{draft.pending()};
    auto const& original{draft.applied()};
    ApplicationResult result;
    if (!reply.error.empty()) {
        result =
            std::unexpected{errors_.add(ApplicationError::ApplySettings, std::string{reply.error})};
    }
    if (result && category == GameSettingCategory::Video) {
        if (auto verified{window_.verify_preview()}; !verified) {
            result = std::unexpected{
                errors_.add(ApplicationError::ConfigureWindow, std::move(verified.error()))};
        }
    }
    if (result) {
        if (auto saved{settings_.save_category(category, values, original)}; !saved) {
            result = std::unexpected{
                errors_.add(ApplicationError::SaveSettings, std::move(saved.error()))};
        }
    }
    if (!result) {
        menu_.set_transaction(SettingsTransaction::Editing);
        if (category == GameSettingCategory::Video && window_.has_preview()) {
            revert_display(host::ViewportOperation::Rollback);
        }
        if (category == GameSettingCategory::Video) {
            endpoint_.apply_settings({host::PreferenceOperation::Restore, original.video});
        }
        std::println(stderr, "{}", errors_.message(result.error()));
    } else {
        switch (category) {
            case GameSettingCategory::Video:
                settings_.apply(values.video);
                window_.keep_preview(settings_);
                break;
            case GameSettingCategory::Audio:
                settings_.apply(values.audio);
                break;
            case GameSettingCategory::Controls:
                settings_.apply(values.controls);
                input_.refresh_bindings();
                break;
            default:
                break;
        }
        draft.begin(settings_.view().applied_values, settings_.view().defaults);
        work_.close_settings_prompt(menu_, SettingsPromptResult::Saved);
    }
}

void Application::show_error(ApplicationError reason, std::string message) {
    auto const error{errors_.add(reason, std::move(message))};
    std::println(stderr, "{}", errors_.message(error));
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
        auto const error{
            errors_.add(ApplicationError::LoadCatalog, levels::format_diagnostics(loaded.error()))};
        std::println(stderr, "{}", errors_.message(error));
        return;
    }

    auto rows{bridge::make_catalog_rows(
        *loaded, profiles_.active_records(), settings_.application().unlock_all_levels)};
    auto const count{static_cast<std::size_t>(
        std::ranges::count(rows.levels, true, &presentation::LevelListing::unlocked))};
    if (count > LevelIndex::invalid) {
        menu_.clear_catalog();
        auto const error{errors_.add(ApplicationError::LoadCatalog,
                                     "Too many unlocked levels (maximum 65535).")};
        std::println(stderr, "{}", errors_.message(error));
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

    level_definitions_.reserve(count);
    level_sources_.reserve(count);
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

auto Application::resolve_level(LevelHandle handle) const
    -> std::expected<LevelIndex, std::string> {
    assert(level_definitions_.size() == level_sources_.size());
    if (handle.generation() != level_generation_ || handle.index() >= level_definitions_.size()) {
        return std::unexpected{
            std::format("Invalid level index {} in generation {} (current generation {}).",
                        handle.index(),
                        handle.generation(),
                        level_generation_)};
    }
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
            std::println(stderr, "{}", report.error());
        }
    }
    std::vector<std::string> outcome_ids;
    if (auto const* report{profile_browser_.loaded_profile_report()};
        report && report->metadata.profile_id.ref() == selected_profile_id) {
        for (auto const& row : report->outcomes) {
            outcome_ids.push_back(row.outcome_id);
        }
    }
    menu_.replace_outcomes(std::move(outcome_ids));
}

void Application::profile_action(MenuControl action) {
    using Result = profiles::CreateProfileResult;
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
            if (auto saved{profiles_.reset_test_profile(profiles::sample_profile_records())};
                !saved) {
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
    } else if (result == Result::persistence_failed && action != MenuControl::ConfirmCreate) {
        auto const reason{action == MenuControl::RefreshProfiles ? ApplicationError::OpenProfiles
                                                                 : ApplicationError::SaveProfile};
        show_error(reason, std::move(detail));
    } else if (result == Result::persistence_failed) {
        auto const error{errors_.add(ApplicationError::SaveProfile, std::move(detail))};
        std::println(stderr, "{}", errors_.message(error));
    }
    publish_profiles();
}
}
