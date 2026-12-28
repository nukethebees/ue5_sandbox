#include <ioj/sim/levels/level_sim.h>

#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/parallel_for.h>
#include <ioj/sim/capital_ships/phase_interface.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/fighters/phase_interface.h>
#include <ioj/sim/health_manager.h>
#include <ioj/sim/lasers/phase_interface.h>
#include <ioj/sim/levels/event_handle.h>
#include <ioj/sim/player/fire_requests.h>
#include <ioj/sim/player/phase_interface.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/tasks/task_allocation_context.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/turrets/phase_interface.h>
#include <ioj/vector_views.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace ioj::sim {

/* **************************************** */
// Construction and lifecycle
/* **************************************** */
LevelSim::LevelSim(LevelSimInitData data,
                   std::pmr::memory_resource& memory,
                   std::optional<LevelResult>& tick_zero_end_result)
    : LevelSim{std::move(data), memory, tick_zero_end_result, parallel_worker_count()} {}

LevelSim::LevelSim(LevelSimInitData&& data,
                   std::pmr::memory_resource& memory,
                   std::optional<LevelResult>& tick_zero_end_result,
                   std::uint32_t const worker_count)
    : clock_{data.clock_settings}
    , tick_scratch_{worker_count}
    , phase_scratch_{worker_count}
    , explosions_{memory}
    , missiles_{memory, data.missiles, clock_}
    , mines_{memory}
    , entity_tables_{memory}
    , spatial_queries_{data.collision.grid_spec, data.collision.entity_bounds, memory}
    , damage_per_overlap_detection_{data.collision.overlap_response.damage_per_overlap_detection}
    , player_ship_simulation_{data.player.value_or(player::PlayerSpawnData{}),
                              clock_,
                              data.missiles.fire_cooldown}
    , input_queue_{memory}
    , fighters_simulation_{memory}
    , capital_ships_simulation_{memory}
    , turrets_simulation_{memory}
    , task_manager_{memory}
    , conditions_{memory}
    , timers_{memory}
    , level_metadata_{std::move(data.level_metadata)}
    , event_manager_{memory}
    , spawn_manager_{
          data.fighter_launch_points,
          data.column_launch_count,
          data.fighters.max_live_auto_spawned_fighters.get(),
          data.participating_team_count,
          data.fighters.avoidance_clearance_buffer,
          memory,
      } {
    conditions_ = std::move(data.conditions);
    timers_ = std::move(data.timers);
    event_manager_ = std::move(data.level_events);

    initialise_subsystems(data);

    auto const player_id{player_ship_simulation_.entity_id()};
    spawn_manager_.initialise(event_manager_.spawn_count() +
                              static_cast<std::uint32_t>(player_id.is_valid()));
    if (data.player_entity_ref.is_valid()) {
        spawn_manager_.set_entity_id(data.player_entity_ref, player_id);
    }

    event_manager_.dispatch_preparation(spawn_manager_, level_spawn_context());

    spatial_queries_.refresh_spatial_index(entity_tables_);

    clock_.reset();
    state_ = LevelState::Paused;
    tick_zero_end_result = event_manager_.dispatch_tick_end(timers_, clock_, state_, points_);
}
void LevelSim::start() {
    assert(state_ == LevelState::Paused);
    state_ = LevelState::Running;
}
void LevelSim::pause() {
    assert(state_ == LevelState::Paused || state_ == LevelState::Running);
    event_manager_.enqueue(EventHandle::make_pause());
}
void LevelSim::resume() {
    assert(state_ == LevelState::Paused || state_ == LevelState::Running);
    event_manager_.enqueue(EventHandle::make_resume());
}
auto LevelSim::requested_state() const -> LevelState {
    auto state{state_};
    if (state == LevelState::Stopped) {
        return state;
    }

    for (auto event : event_manager_.pending_tick_end_events()) {
        switch (event.kind()) {
            case EventKind::Pause:
                state = LevelState::Paused;
                break;
            case EventKind::Resume:
                state = LevelState::Running;
                break;
            case EventKind::StopRun:
                return LevelState::Stopped;
            default:
                break;
        }
    }
    return state;
}

/* **************************************** */
// Subsystem setup
/* **************************************** */
auto LevelSim::level_spawn_context() -> LevelSpawnContext {
    return {capital_ships_simulation_,
            turrets_simulation_,
            fighters_simulation_,
            {entity_tables_, clock_, entity_ledger_, task_manager_}};
}
void LevelSim::initialise_subsystems(LevelSimInitData const& data) {
    if (data.player) {
        player::InitialisationInterface{player_ship_simulation_}.initialise(
            *data.player, entity_ledger_, entity_tables_);
    }

    capital_ships::InitialisationInterface{capital_ships_simulation_}.initialise(
        data.capital_ships.max_health);
    fighters::InitialisationInterface{fighters_simulation_}.initialise(
        data.fighters, data.fighter_fire_point_distance, clock_);
    turrets::InitialisationInterface{turrets_simulation_}.initialise(
        data.turrets, data.turret_fire_point_offset, clock_);
    lasers::InitialisationInterface{lasers_simulation_}.initialise(data.lasers);
    explosions_.initialise(data.mines.explosion, data.missiles.explosion);
    mines_.initialise(data.mine_positions, entity_ledger_, entity_tables_);
}

/* **************************************** */
// Level results
/* **************************************** */
auto LevelSim::stop_run(RunOutcome const outcome) -> std::optional<LevelResult> {
    if (state_ == LevelState::Stopped) {
        return {};
    }

    event_manager_.enqueue(EventHandle::make_stop_run(outcome));
    for (;;) {
        if (auto result{event_manager_.dispatch_tick_end(timers_, clock_, state_, points_)}) {
            return result;
        }
    }
}

/* **************************************** */
// Simulation
/* **************************************** */
auto LevelSim::advance(time_type const dt) -> std::optional<LevelResult> {
    SANDBOX_PROFILE_SCOPE("LevelSim::advance");
    auto result{event_manager_.dispatch_tick_end(timers_, clock_, state_, points_)};
    if (state_ != LevelState::Running) {
        return result;
    }

    clock_.add_time(dt);

    while (clock_.try_tick()) {
        auto const tick_period{static_cast<float>(clock_.tick_period())};
        advance_tick(tick_period);

        profiling::mark_frame("Simulation");
        result = event_manager_.dispatch_tick_end(timers_, clock_, state_, points_);
        if (state_ != LevelState::Running) {
            break;
        }
    }
    return result;
}

/* **************************************** */
// Tick phases
/* **************************************** */
void LevelSim::advance_tick(float const tick_period) {
    SANDBOX_PROFILE_SCOPE("LevelSim::advance_tick");
#ifdef IOJ_WITH_TRACY
    // Bind the label to the tick zone outside the nested resolution scope.
    auto const label_tick = [&] {
        ZoneTextF("tick=%llu",
                  static_cast<unsigned long long>(clock_.get_completed_ticks().value()));
    };
#endif
    auto* const ship{player_ship_simulation_.is_alive(entity_tables_) ? &player_ship_simulation_
                                                                      : nullptr};

    {
        fighters::PreparationInterface fighters_phase{fighters_simulation_};
        turrets::PreparationInterface turrets_phase{turrets_simulation_};
        lasers::PreparationInterface lasers_phase{lasers_simulation_};

        SANDBOX_PROFILE_SCOPE("Preparation");
        clock_.transition_to(SimulationPhase::Preparation);

        auto const spawn_context{level_spawn_context()};
        event_manager_.dispatch_preparation(spawn_manager_, spawn_context);
        spawn_manager_.commit_carrier_launches(spawn_context);

        {
            SANDBOX_PROFILE_SCOPE("Commit missile launches");
            missiles_.commit_launches(entity_ledger_, entity_tables_);
        }
        lasers_phase.commit_spawns({clock_});

        if (ship) {
            player::PreparationInterface{*ship}.prepare_tick(tick_period);
        }
        fighters_phase.prepare_tick();
        turrets_phase.prepare_tick();
    }

    {
        auto& tick_coordinator{tick_scratch_.coordinator()};
        std::pmr::vector<lasers::LaserIndex> laser_removals{&tick_coordinator};
        {
            FrameArray<EntityId> fighter_fire_ids{&tick_coordinator};
            player::FireRequests player_fire_requests{};

            {
                fighters::ThinkingInterface fighters_phase{fighters_simulation_};
                turrets::ThinkingInterface turrets_phase{turrets_simulation_};

                SANDBOX_PROFILE_SCOPE("Thinking");
                clock_.transition_to(SimulationPhase::Thinking);

                auto& phase_coordinator{phase_scratch_.coordinator()};
                task_manager_.allocate({
                    .ledger = entity_ledger_,
                    .events = event_manager_,
                    .conditions = conditions_,
                    .entities = spawn_manager_.entity_ids(),
                    .executors = entity_tables_.executors(),
                    .scratch_resource = phase_coordinator,
                });

                spawn_manager_.queue_fighter_spawns(
                    tick_period, entity_tables_, spatial_queries_.local_entity_bounds());

                turrets::ThinkingInputs const turret_inputs{
                    entity_tables_,
                    clock_,
                    spatial_queries_,
                    lasers_simulation_,
                    phase_coordinator,
                };
                auto const& fighters{fighters_simulation_.entities()};
                auto const fighter_ids{fighters.entity_ids()};
                auto const shared_locations{entity_tables_.locations(EntityType::Fighter)};
                auto const shared_rows{entity_tables_.rows(EntityType::Fighter)};
                auto const fighter_count{fighters.size()};
                FrameArray<float> xs{&phase_coordinator};
                FrameArray<float> ys{&phase_coordinator};
                FrameArray<float> zs{&phase_coordinator};
                {
                    SANDBOX_PROFILE_SCOPE("Gather fighter locations");
                    xs.set_num(fighter_count);
                    ys.set_num(fighter_count);
                    zs.set_num(fighter_count);
                    Vec3fView<false> const local_locations{
                        fighter_count, xs.data(), ys.data(), zs.data()};
                    for (std::uint32_t row{}; row < fighter_count; ++row) {
                        local_locations.set(
                            row, shared_locations[shared_rows[fighter_ids[row].index()]]);
                    }
                }

                fighters::ThinkingInputs const fighter_inputs{
                    .entity_tables = entity_tables_,
                    .locations = {fighter_count, xs.data(), ys.data(), zs.data()},
                    .clock = clock_,
                    .task_manager = task_manager_,
                    .collision_radius = spatial_queries_.entity_type_radius(EntityType::Fighter),
                    .spatial_query_manager = spatial_queries_,
                    .scratch_resource = phase_coordinator,
                    .pending_fire_ids = fighter_fire_ids,
                };

                turrets_phase.think(turret_inputs);
                fighters_phase.think(fighter_inputs);
                if (ship) {
                    player_fire_requests = player::ThinkingInterface{*ship}.think(
                        tick_period, entity_tables_, input_queue_.view());
                    input_queue_.clear_events();
                }

                entity_tables_.update_orientations();
                fighters_phase.generate_fire_commands(fighter_inputs);
                turrets_phase.generate_fire_commands(turret_inputs);
            }
            {
                SANDBOX_PROFILE_SCOPE("Reset phase scratch");
                phase_scratch_.reset();
            }

            {
                fighters::ActionInterface fighters_phase{fighters_simulation_};
                lasers::ActionInterface lasers_phase{lasers_simulation_};

                SANDBOX_PROFILE_SCOPE("Action");
                clock_.transition_to(SimulationPhase::Action);

                auto& phase_coordinator{phase_scratch_.coordinator()};
                {
                    lasers::ActionInputs const inputs{
                        tick_period,
                        health_manager_,
                        spatial_queries_,
                        entity_tables_,
                        phase_coordinator,
                        laser_removals,
                    };
                    lasers_phase.simulate(inputs);
                    {
                        SANDBOX_PROFILE_SCOPE("Resolve explosions");
                        explosions_.resolve(spatial_queries_, health_manager_);
                    }
                }

                if (ship) {
                    auto const input{input_queue_.view()};
                    player::ActionInputs const inputs{
                        .laser_simulation = lasers_simulation_,
                        .missiles = missiles_,
                        .tables = entity_tables_,
                        .dt = tick_period,
                        .pitch = input.pitch,
                        .yaw = input.yaw,
                        .fire_requests = player_fire_requests,
                    };
                    player::ActionInterface{*ship}.apply_movement(inputs);
                }

                {
                    fighters::ActionInputs const fighter_inputs{
                        lasers_simulation_,
                        fighter_fire_ids,
                        entity_tables_,
                    };
                    entity_tables_.integrate_motion(tick_period);
                    fighters_phase.emit_fire_commands(fighter_inputs);
                }

                detect_and_handle_overlaps(phase_coordinator);
                {
                    SANDBOX_PROFILE_SCOPE("Expire missiles");
                    missiles_.expire(health_manager_);
                }
            }
            {
                SANDBOX_PROFILE_SCOPE("Reset phase scratch");
                phase_scratch_.reset();
            }
        }

        {
            auto removals{make_enum_array<EntityType>(
                [&tick_coordinator] { return std::pmr::vector<EntityId>{&tick_coordinator}; })};

            SANDBOX_PROFILE_SCOPE("Resolution");
            clock_.transition_to(SimulationPhase::Resolution);

            {
                health_manager_.resolve_changes(entity_tables_,
                                                entity_ledger_,
                                                missiles_,
                                                explosions_,
                                                clock_.get_completed_ticks(),
                                                removals);
                if (!removals[EntityType::Fighter].empty()) {
                    {
                        SANDBOX_PROFILE_SCOPE("Unregister dead fighters");
                        task_manager_.unregister_dead_fighters(entity_ledger_);
                    }
                }

                // Evaluate final health and deaths before retirement.
                conditions_.commit_latches();
                {
                    SANDBOX_PROFILE_SCOPE("Advance timers");
                    timers_.tick(1);
                }
                assert(is_lookup_allowed(clock_));
                conditions_.evaluate({entity_ledger_,
                                      timers_,
                                      spawn_manager_.entity_ids(),
                                      entity_tables_,
                                      phase_scratch_.coordinator()});
                event_manager_.collect_ready(conditions_);
            }
            {
                SANDBOX_PROFILE_SCOPE("Reset phase scratch");
                phase_scratch_.reset();
            }

            capital_ships::ResolutionCommitInterface capital_ships_commit{
                capital_ships_simulation_};
            fighters::ResolutionCommitInterface fighters_commit{fighters_simulation_};
            turrets::ResolutionCommitInterface turrets_commit{turrets_simulation_};
            lasers::ResolutionCommitInterface lasers_commit{lasers_simulation_};

            {
                SANDBOX_PROFILE_SCOPE("ResolutionCommit");
                clock_.transition_to(SimulationPhase::ResolutionCommit);
                fighters::ResolutionCommitInputs const fighter_inputs{
                    entity_tables_, clock_, removals[EntityType::Fighter]};
                capital_ships::ResolutionCommitInputs const capital_inputs{
                    entity_tables_, clock_, removals[EntityType::CapitalShip]};
                turrets::ResolutionCommitInputs const turret_inputs{
                    entity_tables_, clock_, removals[EntityType::Turret]};

                {
                    SANDBOX_PROFILE_SCOPE("Retire entities");
                    entity_tables_.remove(removals[EntityType::PlayerShip]);
                    capital_ships_commit.remove_entities(capital_inputs);
                    fighters_commit.remove_entities(fighter_inputs);
                    turrets_commit.remove_entities(turret_inputs);
                    lasers_commit.cleanup_instances({laser_removals, clock_});
                    missiles_.commit_removals(entity_tables_, removals[EntityType::Missile]);
                    mines_.commit_removals(entity_tables_, removals[EntityType::Mine]);
                }
            }
            {
                SANDBOX_PROFILE_SCOPE("Reset phase scratch");
                phase_scratch_.reset();
            }

            capital_ships_commit.finish_action();
            fighters_commit.finish_action();
            turrets_commit.finish_action();
            lasers_commit.finish_action();
            clock_.complete_tick();
#ifdef IOJ_WITH_TRACY
            label_tick();
#endif
        }
    }
    {
        SANDBOX_PROFILE_SCOPE("Reset tick scratch");
        tick_scratch_.reset();
    }
}

/* **************************************** */
// Spatial queries and collision damage
/* **************************************** */

void LevelSim::detect_and_handle_overlaps(std::pmr::memory_resource& scratch) {
    assert(is_lookup_allowed(clock_));

    SANDBOX_PROFILE_SCOPE("Refresh spatial index and detect overlaps");

    spatial_queries_.refresh_spatial_index(entity_tables_);

    FrameArray<OverlapEntryCount> counts{&scratch};
    spatial_queries_.detect_overlaps(counts);

    auto const entity_count{counts.num()};
    if (entity_count == 0) {
        return;
    }

    {
        SANDBOX_PROFILE_SCOPE("Pack overlap damage");
        auto const [changes, first] = health_manager_.append_uninitialised(entity_count);
        auto const recipients{changes.recipients(first)};
        auto const deltas{changes.deltas(first)};
        auto const instigators{changes.instigators(first)};
        auto const ids{spatial_queries_.entity_collision_bounds().entity_ids()};

        HealthChangeCount written{};
        for (EntityAabbRow row{}; row < entity_count; ++row) {
            auto const count{counts[row]};
            if (count != 0) {
                auto const damage{std::int64_t{damage_per_overlap_detection_} * count};
                auto const capped{std::min<std::int64_t>(damage, INT32_MAX)};
                recipients[written] = ids[row];
                deltas[written] = -static_cast<Health::value_type>(capped);
                instigators[written] = {};
                ++written;
            }
        }

        changes.unchecked_resize(first + written);
    }
}

} // namespace ioj::sim
