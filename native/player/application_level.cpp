#include "player/active_level.h"
#include "player/application.h"
#include "player/cli_args.h"
#include <ioj/bridge/completed_level.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/files.h>
#include <ioj/host/messages.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/profiles/level_score.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/vector_value_math.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <print>
#include <string>
#include <utility>

namespace ioj {
#if !IOJ_SHIPPING
void ActiveLevel::capture_observer_pick_bounds() {
    auto const bounds{simulation.spatial_query_manager().entity_collision_bounds()};
    auto const ids{bounds.entity_ids()};
    auto const minimum{bounds.view_min_points().resolve()};
    auto const maximum{bounds.view_max_points().resolve()};
    auto const& lookups{simulation.entity_tables().lookups};

    // The host returns the camera ray after the next simulation advance.
    inspectable_entities.clear();
    inspectable_entities.reserve(ids.size());
    for (std::uint32_t row{}; row < ids.size(); ++row) {
        if (lookups.has_live_handle(ids[row])) {
            inspectable_entities.push_back({ids[row], {minimum[row], maximum[row]}});
        }
    }
}
void ActiveLevel::pick_observer_entity(host::ObserverPickRay const& ray) {
    auto const [origin, direction, tolerance_per_cm]{ray};
    auto const& spatial{simulation.spatial_query_manager()};
    auto const reach{size(origin) + size(sim::collision::grid_half_size(spatial.grid_spec()))};
    auto const delta{direction * reach};
    Vector3f inverse{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (delta[axis] != 0.f) {
            inverse[axis] = 1.f / delta[axis];
        }
    }

    selected_entity = {};
    auto nearest{sim::collision::no_trace_hit};
    sim::EntityId near_miss{};
    auto nearest_expanded{sim::collision::no_trace_hit};
    for (auto const& candidate : inspectable_entities) {
        auto const& box{candidate.bounds};
        auto const t{sim::collision::trace_aabb(origin, inverse, delta, box.min, box.max)};
        if (t < nearest) {
            nearest = t;
            selected_entity = candidate.id;
        }

        if (selected_entity.is_valid()) {
            continue;
        }

        auto const centre{(box.min + box.max) * 0.5f};
        auto const padding{dot(centre - origin, direction) * tolerance_per_cm};
        if (padding <= 0.f) {
            continue;
        }

        Vector3f const margin{padding, padding, padding};
        auto const expanded_hit{
            sim::collision::trace_aabb(origin, inverse, delta, box.min - margin, box.max + margin)};
        if (expanded_hit < nearest_expanded) {
            nearest_expanded = expanded_hit;
            near_miss = candidate.id;
        }
    }

    if (!selected_entity.is_valid()) {
        selected_entity = near_miss;
    }
}

void Application::show_diagnostics(bool focus) {
    if (auto shown{diagnostics_.show(user_config_directory_, focus)}; !shown) {
        std::println(stderr, "Could not open level diagnostics: {}", shown.error());
    }
}
#endif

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
auto Application::consume_level_replies(host::UnrealMessages const& incoming, ActiveLevel& level)
    -> ApplicationResult {
    SANDBOX_PROFILE_SCOPE("Application::consume_level_replies");
    for (auto const handle : incoming.order) {
        auto const index{handle.index};
        using enum host::UnrealMessageKind;
        switch (handle.kind) {
            case ObserverCameraPosition:
#if !IOJ_SHIPPING
                level.observer_position = incoming.observer_camera_positions[index];
#endif
                break;
            case ObserverPick:
#if !IOJ_SHIPPING
                if (level.control_context() == levels::ControlContext::Observer) {
                    level.pick_observer_entity(incoming.observer_picks[index]);
                    if (level.selected_entity.is_valid()) {
                        if (auto shown{diagnostics_.show_statistics(user_config_directory_)}; !shown) {
                            std::println(stderr, "Could not open level statistics: {}", shown.error());
                        }
                    }
                }
#endif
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
#if !IOJ_SHIPPING
                if (run_mode_ == RunMode::Play) {
                    show_diagnostics(false);
                }
#endif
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
        if (phase_ == PresentationPhase::Presenting &&
            menu_.presentation().screen == MenuScreen::Pause) {
            resume_from_pause(level);
        }
        return;
    }
    dispatch_menu_work(item);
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
        SANDBOX_PROFILE_SCOPE("Application::run_level_turns::frame");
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
#if !IOJ_SHIPPING
        auto const observing{level.control_context() == levels::ControlContext::Observer};
        if (observing) {
            level.capture_observer_pick_bounds();
        }
        if (run_mode_ == RunMode::Play && diagnostics_.visible()) {
            auto const position{observing ? std::optional{level.observer_position} : std::nullopt};
            diagnostics_.draw(simulation, level.source.definition.settings(),
                              position, level.selected_entity);
        }
#endif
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
