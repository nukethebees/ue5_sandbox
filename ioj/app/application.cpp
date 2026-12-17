#include "app/application.h"

#include "app/active_level.h"
#include "app/application_errors.h"
#include "app/application_work.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/input/input_system.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include "app/startup_timings.h"
#include "app/window.h"
#include <ioj/expected.h>
#include <ioj/host/messages.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>

#include <sandbox/profiling/scope.h>
#include <sandbox/simulation_benchmark/benchmark_runner.hpp>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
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
                         s7::S7Sources sources,
                         PlayerSettings settings,
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         RunMode run_mode)
    : errors_{errors}
    , memory_{memory}
    , work_{memory_}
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
// Endpoint replies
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
            work_.order.push_back(ApplicationWork::make_quit());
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

void Application::show_error(ApplicationError reason, std::string message) {
    auto const error{errors_.add(reason, std::move(message))};
    std::println(stderr, "{}", errors_.message(error));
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
    std::size_t benchmark_index{};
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

    std::size_t next_work{};
    while (next_work < work_.order.size() || menu_.screen() == MenuScreen::Main) {
        if (next_work == work_.order.size()) {
            work_.finish_batch();
            next_work = 0;
            if (auto result{run_main_menu(incoming, previous_input)}; !result) {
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
                    auto finished{run_benchmark_launch(request,
                                                       args,
                                                       benchmark_index,
                                                       arena,
                                                       incoming,
                                                       next_work,
                                                       previous_input)};
                    if (!finished) {
                        return std::unexpected{finished.error()};
                    }
                    if (*finished) {
                        return {};
                    }
                } else if (auto result{run_level_session(
                               request, nullptr, arena, incoming, next_work, previous_input)};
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
            case LoopControl::Completed:
                break;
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
        if (auto result{tick_presentation(incoming)}; !result) {
            return result;
        }
        for (auto const handle : incoming.order) {
            if (auto result{consume_reply(incoming, handle)}; !result) {
                return result;
            }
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
auto Application::tick_presentation(host::UnrealMessages& incoming) -> ApplicationResult {
    SANDBOX_PROFILE_SCOPE("Application::tick_presentation");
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

        auto const menu_frame{menu_ui_.draw(screen, size, input_.events(), pixel_density, work_)};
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
        if (menu_.transaction() == SettingsTransaction::Closing) {
            menu_.close_settings_prompt(item.close_settings_prompt());
        }
    }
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
    auto built{benchmark ? simulation_benchmark::compile_workload(definition, *benchmark, memory_)
                         : sim::make_level_simulation_init_data(
                               definition, sim::LevelSimInitData{memory_}, timing)};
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
        ActiveLevel level{arena, request, std::move(*built), tick_zero_end_result};
        result = capture_exceptions(errors_, [&]() -> ApplicationResult {
            if (tick_zero_end_result) {
                work_.complete_level(*tick_zero_end_result);
            }
            menu_.begin_level();
            return run_level_turns(level,
                                   level_sources_[index->value()],
                                   request.direct,
                                   benchmark,
                                   incoming,
                                   next_work,
                                   previous_input);
        });
        close_level(level, result);
        return {};
    })};
    if (!constructed) {
        return launch_failure(errors_.message(constructed.error()));
    }
    return result;
}
void Application::close_level(ActiveLevel& level, ApplicationResult& result) {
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
        finish_level(simulation, *completed, result);
        return {};
    })};
    if (!finalized) {
        endpoint_.clear();
        errors_.include_failure(result, finalized);
    }
}
}
