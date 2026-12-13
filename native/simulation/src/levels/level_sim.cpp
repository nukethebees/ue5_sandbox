#include <ioj/sim/levels/level_sim.h>

#include <ioj/sim/capital_ships/phase_interface.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/motion.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/fighters/phase_interface.h>
#include <ioj/sim/lasers/phase_interface.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/player/phase_interface.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/tasks/task_allocation_context.h>
#include <ioj/sim/turrets/phase_interface.h>

#include <algorithm>
#include <cassert>
#include <initializer_list>
#include <optional>
#include <utility>

namespace ioj::sim {

/* **************************************** */
// Construction and lifecycle
/* **************************************** */
LevelSim::LevelSim(LevelSimInitData data, std::pmr::memory_resource& memory,
                   std::optional<LevelResult>& tick_zero_end_result)
    : clock_{data.clock_settings}
    , memory_manager_{
          memory,
          data.tick_memory_capacity_bytes,
          data.phase_memory_capacity_bytes,
      }
    , frame_events_{memory_manager_.level_memory()}
    , entity_ledger_{memory_manager_.level_memory()}
    , damage_queue_{memory_manager_.level_memory()}
    , explosions_{memory_manager_.level_memory()}
    , missiles_{memory_manager_.level_memory()}
    , mines_{memory_manager_.level_memory()}
    , entity_tables_{memory_manager_.level_memory()}
    , spatial_queries_{memory_manager_.level_memory()}
    , overlap_handler_{data.collision.overlap_response.damage_per_overlap_detection}
    , overlap_candidates_{&memory_manager_.level_memory()}
    , lasers_simulation_{memory_manager_.level_memory()}
    , fighters_simulation_{memory_manager_.level_memory()}
    , capital_ships_simulation_{memory_manager_.level_memory()}
    , turrets_simulation_{memory_manager_.level_memory()}
    , task_manager_{memory_manager_.level_memory()}
    , conditions_{memory_manager_.level_memory()}
    , timers_{memory_manager_.level_memory()}
    , level_metadata_{std::move(data.level_metadata)}
    , event_manager_{memory_manager_.level_memory()}
    , spawn_manager_{
          data.fighter_launch_points,
          data.column_launch_count,
          data.fighters.max_live_auto_spawned_fighters.get(),
          data.participating_team_count,
          data.fighters.avoidance_clearance_buffer,
          memory_manager_.level_memory(),
      }
    {
    conditions_ = std::move(data.conditions);
    timers_ = std::move(data.timers);
    event_manager_ = std::move(data.level_events);

    spatial_queries_.initialise(data.collision.grid_spec, data.collision.entity_bounds);
    {
        auto& scratch{memory_manager_.phase_memory()};
        FrameScratchScope scope{scratch};
        spatial_queries_.set_static_collision(std::move(data.collision.static_bounds), scratch);
    }

    initialise_subsystems(data);

    spawn_manager_.initialise(event_manager_.spawn_count() +
                              static_cast<std::uint32_t>(player_ship_simulation_.has_value()));
    if (data.player_entity_ref.is_valid()) {
        spawn_manager_.set_entity_id(data.player_entity_ref,
                                     player_ship_simulation_->unique_entity_id);
    }

    event_manager_.dispatch_preparation(spawn_manager_, level_spawn_context());

    if (player_ship_simulation_) {
        player_ship_simulation_->update_entity_lookup_table(entity_tables_, clock_);
    }
    capital_ships::InitialisationInterface{capital_ships_simulation_}.update_entity_lookup_table(
        entity_tables_, clock_);
    fighters::InitialisationInterface{fighters_simulation_}.update_entity_lookup_table(
        entity_tables_, clock_);
    turrets::InitialisationInterface{turrets_simulation_}.update_entity_lookup_table(entity_tables_,
                                                                                     clock_);
    refresh_spatial_index();

    frame_events_.clear(clock_.get_completed_ticks());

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
    event_manager_.enqueue(EventHandle{0, EventKind::Pause});
}
void LevelSim::resume() {
    assert(state_ == LevelState::Paused || state_ == LevelState::Running);
    event_manager_.enqueue(EventHandle{0, EventKind::Resume});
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
            case EventKind::Win:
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
    return {frame_events_.capital_changes,
            frame_events_.turret_changes,
            capital_ships_simulation_,
            turrets_simulation_,
            fighters_simulation_,
            {entity_tables_, clock_, entity_ledger_, task_manager_}};
}
void LevelSim::initialise_subsystems(LevelSimInitData const& data) {
    if (data.player) {
        auto& simulation{player_ship_simulation_.emplace(memory_manager_.level_memory())};
        player::InitialisationInterface{simulation}.initialise(
            *data.player, entity_tables_, entity_ledger_, clock_, data.missiles.fire_cooldown);
    }

    capital_ships::InitialisationInterface{capital_ships_simulation_}.initialise(
        data.capital_ships.max_health);
    fighters::InitialisationInterface{fighters_simulation_}.initialise(data.fighters, clock_);
    turrets::InitialisationInterface{turrets_simulation_}.initialise(data.turrets, clock_);
    lasers::InitialisationInterface{lasers_simulation_}.initialise(data.lasers);
    missiles_.initialise(data.missiles, clock_);
    explosions_.initialise(data.mines.explosion, data.missiles.explosion);
    mines_.initialise(data.mine_positions, entity_ledger_, entity_tables_);
}

/* **************************************** */
// Level results
/* **************************************** */
auto LevelSim::stop_run(RunEndReason const reason) -> std::optional<LevelResult> {
    if (state_ == LevelState::Stopped) {
        return {};
    }

    event_manager_.enqueue_stop(reason);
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
    frame_events_.clear(clock_.get_completed_ticks());
    auto result{event_manager_.dispatch_tick_end(timers_, clock_, state_, points_)};
    if (state_ != LevelState::Running) {
        return result;
    }

    clock_.add_time(dt);

    while (clock_.try_tick()) {
        auto const tick_period{static_cast<float>(clock_.tick_period())};
        if (!player_ship_simulation_) {
            advance_tick<TickPlayerShipState::NotPresent>(tick_period);
        } else if (player_ship_simulation_->is_alive(entity_tables_.health)) {
            advance_tick<TickPlayerShipState::PresentAlive>(tick_period);
        } else {
            advance_tick<TickPlayerShipState::PresentDead>(tick_period);
        }

        frame_events_.ticks.push_back(
            {frame_events_.deaths.num(),
             frame_events_.laser_impacts.num(),
             frame_events_.capital_changes.num(),
             frame_events_.turret_changes.num(),
             static_cast<std::uint32_t>(frame_events_.explosions.size())});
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
template <TickPlayerShipState PlayerState>
void LevelSim::advance_tick(float const tick_period) {
    SANDBOX_PROFILE_SCOPE("LevelSim::advance_tick");
    {
        capital_ships::PreparationInterface capital_ships_phase{capital_ships_simulation_};
        fighters::PreparationInterface fighters_phase{fighters_simulation_};
        turrets::PreparationInterface turrets_phase{turrets_simulation_};
        lasers::PreparationInterface lasers_phase{lasers_simulation_};

        SANDBOX_PROFILE_SCOPE("Preparation");
        clock_.transition_to(SimulationPhase::Preparation);

        auto const previous_issued_counts{entity_ledger_.issued_counts()};
        auto const spawn_context{level_spawn_context()};
        event_manager_.dispatch_preparation(spawn_manager_, spawn_context);
        spawn_manager_.commit_carrier_launches(spawn_context);

        missiles_.commit_launches(entity_ledger_, entity_tables_);
        lasers_phase.commit_spawns({clock_});

        collect_spawn_candidates(previous_issued_counts);

        if (clock_.get_completed_ticks().value() == 0) {
            auto const ids{mines_.entities().entity_ids()};
            overlap_candidates_.insert(overlap_candidates_.end(), ids.begin(), ids.end());
        }

        if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
            player::PreparationInterface{*player_ship_simulation_}.prepare_tick(
                tick_period, entity_tables_, clock_);
        } else if constexpr (PlayerState == TickPlayerShipState::PresentDead) {
            player_ship_simulation_->update_entity_lookup_table(entity_tables_, clock_);
        }
        capital_ships_phase.prepare_tick(entity_tables_, clock_);
        fighters_phase.prepare_tick(spawn_context.fighter_inputs);
        turrets_phase.prepare_tick(entity_tables_, clock_);

        spatial_queries_.bind_motion(read_access());
    }

    {
        std::pmr::vector<MissileIndex> missile_removals{&memory_manager_.tick_memory()};
        std::pmr::vector<lasers::LaserIndex> laser_removal_indices{&memory_manager_.tick_memory()};
        {
            FrameArray<std::uint32_t> fighter_fire_indices{&memory_manager_.tick_memory()};

            {
                fighters::ThinkingInterface fighters_phase{fighters_simulation_};
                turrets::ThinkingInterface turrets_phase{turrets_simulation_};

                auto& phase_memory{memory_manager_.phase_memory()};
                FrameScratchScope scratch_scope{phase_memory};

                SANDBOX_PROFILE_SCOPE("Thinking");
                clock_.transition_to(SimulationPhase::Thinking);

                task_manager_.allocate({
                    .level = read_access(),
                    .events = event_manager_,
                    .conditions = conditions_,
                    .entities = spawn_manager_.entity_ids(),
                    .executors = entity_tables_.executors,
                    .scratch_resource = phase_memory,
                });

                spawn_manager_.queue_fighter_spawns(
                    tick_period,
                    capital_ships_simulation_.get_entities(),
                    entity_tables_.lookups.for_type(EntityType::CapitalShip).entries(),
                    spatial_queries_.local_entity_bounds());

                turrets::ThinkingInputs const turret_inputs{
                    entity_tables_, clock_, spatial_queries_, lasers_simulation_, phase_memory};
                fighters::ThinkingInputs const fighter_inputs{
                    .entity_tables = entity_tables_,
                    .clock = clock_,
                    .task_manager = task_manager_,
                    .collision_radius = spatial_queries_.entity_type_radius(EntityType::Fighter),
                    .spatial_query_manager = spatial_queries_,
                    .scratch_resource = phase_memory,
                    .pending_fire_indices = fighter_fire_indices,
                };

                turrets_phase.think(turret_inputs);
                fighters_phase.think(fighter_inputs);
                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player::ThinkingInterface{*player_ship_simulation_}.think(tick_period,
                                                                              frame_events_.player);
                }

                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player::ThinkingInterface{*player_ship_simulation_}.generate_fire_commands();
                }
                update_orientations(entity_tables_.shared.turning);
                fighters_phase.generate_fire_commands(fighter_inputs);
                turrets_phase.generate_fire_commands(turret_inputs);
            }

            {
                fighters::ActionInterface fighters_phase{fighters_simulation_};
                lasers::ActionInterface lasers_phase{lasers_simulation_};
                auto& phase_memory{memory_manager_.phase_memory()};
                FrameScratchScope scratch_scope{phase_memory};

                SANDBOX_PROFILE_SCOPE("Action");
                clock_.transition_to(SimulationPhase::Action);

                {
                    lasers::ActionInputs const inputs{
                        frame_events_.laser_impacts,
                        tick_period,
                        damage_queue_,
                        spatial_queries_,
                        entity_tables_.lookups,
                        phase_memory,
                        laser_removal_indices,
                    };
                    lasers_phase.simulate(inputs);
                    explosions_.resolve(spatial_queries_, damage_queue_, frame_events_.explosions);
                }

                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    auto const before{player_ship_simulation_->physical_state().transform};
                    player::ActionInputs const inputs{
                        lasers_simulation_, frame_events_.player, missiles_};
                    player::ActionInterface{*player_ship_simulation_}.apply_movement(inputs);
                    track_player_movement(player_ship_simulation_->unique_entity_id,
                                          before,
                                          player_ship_simulation_->physical_state().transform);
                }

                {
                    fighters::ActionInputs const fighter_inputs{
                        tick_period,
                        lasers_simulation_,
                        phase_memory,
                        fighter_fire_indices,
                        entity_tables_,
                    };
                    integrate_motion(entity_tables_.shared.motion, tick_period);
                    missiles_.finish_motion(entity_tables_);
                    fighters_phase.apply_movement(fighter_inputs);
                }

                auto const movers{entity_tables_.shared.motion.const_view().entity_ids()};
                overlap_candidates_.insert(overlap_candidates_.end(), movers.begin(), movers.end());
                detect_and_handle_overlaps(phase_memory);
                missiles_.expire(damage_queue_);
            }
        }

        {
            capital_ships::ResolutionInterface capital_ships_phase{capital_ships_simulation_};
            fighters::ResolutionInterface fighters_phase{fighters_simulation_};
            turrets::ResolutionInterface turrets_phase{turrets_simulation_};
            auto& phase_memory{memory_manager_.phase_memory()};
            std::pmr::vector<MineIndex> mine_removals{&memory_manager_.tick_memory()};
            std::pmr::vector<std::uint32_t> fighter_removal_indices{&memory_manager_.tick_memory()};
            std::pmr::vector<std::uint32_t> capital_removal_indices{&memory_manager_.tick_memory()};
            std::pmr::vector<std::uint32_t> turret_removal_indices{&memory_manager_.tick_memory()};

            SANDBOX_PROFILE_SCOPE("Resolution");
            clock_.transition_to(SimulationPhase::Resolution);

            {
                FrameScratchScope scratch_scope{phase_memory};
                auto& deaths{frame_events_.deaths};
                auto const first_death{deaths.num()};

                damage_queue_.prepare(entity_tables_.lookups, &phase_memory);
                assert(std::ranges::all_of(damage_queue_.all_events().const_view().damage_amounts(),
                                           [](auto amount) { return amount >= 0; }));

                capital_ships::ResolutionInputs const capital_inputs{
                    entity_tables_, damage_queue_, capital_removal_indices, deaths};
                fighters::ResolutionInputs const fighter_inputs{
                    entity_tables_, damage_queue_, fighter_removal_indices, deaths};
                turrets::ResolutionInputs const turret_inputs{
                    entity_tables_, damage_queue_, turret_removal_indices, deaths};

                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player::ResolutionInputs const inputs{
                        entity_tables_.health, damage_queue_, deaths};
                    player::ResolutionInterface{*player_ship_simulation_}.resolve_damage_events(
                        inputs);
                }
                capital_ships_phase.resolve_damage_events(capital_inputs);
                auto const first_fighter{deaths.num()};
                fighters_phase.resolve_damage_events(fighter_inputs);
                auto const fighter_count{deaths.num() - first_fighter};
                turrets_phase.resolve_damage_events(turret_inputs);
                missiles_.resolve(entity_tables_,
                                  damage_queue_,
                                  explosions_,
                                  deaths,
                                  frame_events_.explosions,
                                  missile_removals);
                mines_.resolve(entity_tables_, damage_queue_, explosions_, deaths, mine_removals);

                {
                    SANDBOX_PROFILE_SCOPE("LevelSim::advance::publish_entity_deaths");
                    auto const count{deaths.num() - first_death};
                    auto const tick{clock_.get_completed_ticks()};
                    entity_ledger_.record_deaths(deaths.const_view(first_death, count), tick);
                    if (fighter_count != 0) {
                        task_manager_.unregister_dead_fighters(entity_ledger_);
                    }
                }

                // Evaluate final health and deaths before invalidating row mappings.
                conditions_.commit_latches();
                timers_.tick(1);
                assert(is_lookup_allowed(clock_));
                conditions_.evaluate({entity_ledger_,
                                      timers_,
                                      spawn_manager_.entity_ids(),
                                      spatial_queries_,
                                      entity_tables_,
                                      phase_memory});
                event_manager_.collect_ready(conditions_);
            }

            capital_ships::ResolutionCommitInterface capital_ships_commit{
                capital_ships_simulation_};
            fighters::ResolutionCommitInterface fighters_commit{fighters_simulation_};
            turrets::ResolutionCommitInterface turrets_commit{turrets_simulation_};
            lasers::ResolutionCommitInterface lasers_commit{lasers_simulation_};

            {
                FrameScratchScope scratch_scope{phase_memory};

                SANDBOX_PROFILE_SCOPE("ResolutionCommit");
                clock_.transition_to(SimulationPhase::ResolutionCommit);
                fighters::ResolutionCommitInputs const fighter_inputs{
                    entity_tables_, clock_, fighter_removal_indices, phase_memory};
                capital_ships::ResolutionCommitInputs const capital_inputs{
                    entity_tables_,
                    frame_events_.capital_changes,
                    clock_,
                    capital_removal_indices,
                    phase_memory};
                turrets::ResolutionCommitInputs const turret_inputs{entity_tables_,
                                                                    frame_events_.turret_changes,
                                                                    clock_,
                                                                    turret_removal_indices,
                                                                    phase_memory};

                capital_ships_commit.remove_entities(capital_inputs);
                fighters_commit.remove_entities(fighter_inputs);
                turrets_commit.remove_entities(turret_inputs);
                lasers_commit.cleanup_entities({laser_removal_indices, clock_});
                missiles_.commit_removals(entity_tables_, missile_removals, phase_memory);
                mines_.commit_removals(entity_tables_, mine_removals, phase_memory);
            }

            capital_ships_commit.finish_action();
            fighters_commit.finish_action();
            turrets_commit.finish_action();
            lasers_commit.finish_action();
            clock_.complete_tick();
            damage_queue_.reset();
        }
    }
    memory_manager_.tick_memory().reset();
    memory_manager_.phase_memory().reset();
}

/* **************************************** */
// Spatial queries and collision damage
/* **************************************** */

void LevelSim::refresh_spatial_index() {
    spatial_queries_.refresh_spatial_index(read_access());
}
void LevelSim::collect_spawn_candidates(EntityTypeSizes const& previous_issued_counts) {
    auto const& issued_counts{entity_ledger_.issued_counts()};
    overlap_candidates_.clear();
    for (auto const type : {EntityType::CapitalShip, EntityType::Turret}) {
        auto const end{issued_counts[type]};
        for (auto index{previous_issued_counts[type]}; index < end; ++index) {
            overlap_candidates_.emplace_back(index, type);
        }
    }
}
void LevelSim::track_player_movement(EntityId const player,
                                     Transform3f const& before,
                                     Transform3f const& after) {
    auto const before_location{Vector3f{before.location}};
    auto const after_location{Vector3f{after.location}};
    auto const before_rotation{Rotator3f{before.rotator()}};
    auto const after_rotation{Rotator3f{after.rotator()}};
    if (before_location != after_location || before_rotation != after_rotation) {
        overlap_candidates_.push_back(player);
    }
}
void LevelSim::detect_and_handle_overlaps(FrameMemoryResource& scratch) {
    assert(is_lookup_allowed(clock_));

    SANDBOX_PROFILE_SCOPE("Refresh spatial index and detect overlaps");

    refresh_spatial_index();

    collision::EntityEntityOverlaps entity_overlaps{scratch};
    collision::EntityStaticOverlaps static_overlaps{scratch};
    spatial_queries_.detect_overlaps(
        entity_tables_.lookups, overlap_candidates_, entity_overlaps, static_overlaps, &scratch);
    missiles_.filter_launch_contacts(entity_tables_, entity_overlaps);
    overlap_handler_.handle({entity_overlaps.const_view(), static_overlaps.const_view()},
                            damage_queue_);
}

} // namespace ioj::sim
