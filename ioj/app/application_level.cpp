#include "app/active_level.h"
#include "app/application.h"
#include "app/cli_args.h"
#include <ioj/bridge/completed_level.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/files.h>
#include <ioj/host/messages.h>
#include <ioj/input/observer_speed.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/profiles/level_score.h>
#include <ioj/s7/sources.h>
#include <ioj/sim/levels/level_sim.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <utility>

namespace ioj {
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
auto Application::consume_level_replies(host::UnrealMessages const& incoming, ActiveLevel& level)
    -> ApplicationResult {
    SANDBOX_PROFILE_SCOPE("Application::consume_level_replies");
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

void Application::dispatch_level_menu_work(ApplicationWork item, ActiveLevel& level) {
    if (item.kind() == LoopControl::Navigate &&
        item.navigate() == MenuDestination::make_pause_item(host::PauseMenuItem::Resume)) {
        if (phase_ == PresentationPhase::Presenting && menu_.screen() == MenuScreen::Pause) {
            resume_from_pause(level);
        }
        return;
    }
    dispatch_menu_work(item);
}

auto Application::run_level_turns(ActiveLevel& level,
                                  s7::S7FileIndex source,
                                  bool direct,
                                  simulation_benchmark::BenchmarkOptions const* benchmark,
                                  host::UnrealMessages& incoming,
                                  std::size_t& next_work,
                                  std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    constexpr std::chrono::minutes readiness_timeout{2};
    auto const readiness_deadline{std::chrono::steady_clock::now() + readiness_timeout};
    if (phase_ != PresentationPhase::Initializing) {
        phase_ = PresentationPhase::AwaitingWorld;
        endpoint_.open_level();
    }

    auto const source_path{path_to_utf8(sources_.path(source))};
    bool final_frame_presented{};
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
                case LoopControl::Completed:
                    if (final_frame_presented) {
                        return {};
                    }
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
        SANDBOX_PROFILE_SCOPE("Application::run_level_turns::frame");
        window_.queue_activations(endpoint_);
        prepare_level_frame(level, *index, source_path);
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
        final_frame_presented = completed_frame;
        if (run_mode_ == RunMode::ExitWhenReady && phase_ == PresentationPhase::Presenting &&
            !completed_frame && (work_.order.empty() || only_completion)) {
            work_.order.push_back(ApplicationWork::make_ready());
        }
    }
}
void Application::prepare_level_frame(ActiveLevel& level,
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
        if (auto result{simulation.advance(seconds)}) {
            work_.complete_level(*result);
        }
        auto frame{bridge::level_frame(simulation, level.frame_storage)};
        auto const visual_seconds{
            simulation.state() == sim::LevelState::Running || !frame.events.ticks.empty() ? seconds
                                                                                          : 0.0};
        level.presentation.update(simulation.clock(), visual_seconds, frame);
        endpoint_.present_frame({visual_seconds, frame});
    }
}
void Application::finish_level(sim::LevelSim& simulation,
                               sim::LevelResult const& result,
                               ApplicationResult& session_result) {
    auto const completed{bridge::completed_level(simulation, result)};
    auto const score{profiles::make_level_score(completed, profiles::current_timestamp())};
    if (run_mode_ != RunMode::Benchmark && score) {
        auto saved{profiles_.append_score_record(*score)};
        if (saved) {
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
        endpoint_.finish_level();
    }
}
}
