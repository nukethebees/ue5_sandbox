#include <ioj/sim/levels/level_sim.h>

#include <ioj/sim/beams/energy_beams.h>
#include <ioj/sim/capital_ships/phase_interface.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/fighters/phase_interface.h>
#include <ioj/sim/lasers/phase_interface.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/ordnance/missile_launch.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/player/phase_interface.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/spinners/phase_interface.h>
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
                   std::optional<LevelResult>* tick_zero_end_result)
    : clock_{data.clock_settings}
    , memory_manager_{
          memory,
          data.tick_memory_capacity_bytes,
          data.phase_memory_capacity_bytes,
      }
    , infrastructure_{Health{data.ordnance.missile_health}, memory_manager_.level_memory()}
    , relationships_{data.relationships}
    , economy_{data.economy, data.entity_geometry, memory_manager_.level_memory()}
    , power_collision_{data.economy, memory_manager_.level_memory()}
    , ordnance_{data.ordnance, memory_manager_.level_memory()}
    , missile_platforms_{data.ordnance, data.entity_geometry, memory_manager_.level_memory()}
    , overlap_handler_{data.collision.overlap_response.damage_per_overlap_detection}
    , overlap_candidates_{&memory_manager_.level_memory()}
    , repair_craft_simulation_{data.repair_craft, memory_manager_.level_memory()}
    , task_manager_{memory_manager_.level_memory()}
    , conditions_{std::move(data.conditions)}
    , timers_{std::move(data.timers)}
    , level_metadata_{std::move(data.level_metadata)}
    , event_manager_{std::move(data.level_events), memory_manager_.level_memory()}
    , spawn_manager_{
          data.capital_ships.fighter_spawn_slots_relative_transforms.size(),
          data.fighters.max_live_auto_spawned_fighters.get(),
          data.participating_team_count,
          data.fighters.avoidance_clearance_buffer,
          memory_manager_.level_memory(),
      }
    {
    spatial_queries_.initialise(data.collision.grid_spec, data.collision.entity_bounds);
    spatial_queries_.set_relationships(relationships_);
    {
        auto& scratch{memory_manager_.phase_memory()};
        FrameScratchScope scope{scratch};
        spatial_queries_.set_static_collision(std::move(data.collision.static_bounds), scratch);
    }

    task_manager_.initialise_influence_grid(data.influence_grid);
    task_manager_.configure_aggression(data.aggression.half_life_seconds.get(),
                                       data.aggression.half_saturation.get());
    initialise_subsystems(data);

    spawn_manager_.initialise(event_manager_.spawn_count() +
                              static_cast<std::uint32_t>(data.player_entity_ref.is_valid()));
    if (player_ship_simulation_ && data.player_entity_ref.is_valid()) {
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
    spinners::InitialisationInterface{spinners_simulation_}.update_entity_lookup_table(
        entity_tables_, clock_);
    repair_craft_simulation_.publish(entity_tables_);
    infrastructure_.publish(entity_tables_);
    refresh_spatial_index();
    economy_.prepare(read_access(), beams_.energy());
    beams_.energy().apply_commands();

    frame_events_.clear(clock_.get_completed_ticks());

    clock_.reset();
    state_ = LevelState::Paused;
    auto const result{event_manager_.dispatch_tick_end(timers_, clock_, state_, points_)};
    if (tick_zero_end_result) {
        *tick_zero_end_result = result;
    }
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
            spinners_simulation_,
            fighters_simulation_,
            {entity_tables_, clock_, entity_ledger_},
            repair_craft_simulation_,
            infrastructure_};
}
void LevelSim::initialise_subsystems(LevelSimInitData const& data) {
    if (data.player) {
        auto& simulation{
            player_ship_simulation_.emplace(entity_tables_, memory_manager_.level_memory())};
        player::InitialisationInterface{simulation}.initialise(
            *data.player, entity_tables_, entity_ledger_, clock_);
    }

    capital_ships::InitialisationInterface{capital_ships_simulation_}.initialise(
        data.capital_ships.max_health);
    fighters::InitialisationInterface{fighters_simulation_}.initialise(data.fighters, clock_);
    turrets::InitialisationInterface{turrets_simulation_}.initialise(data.turrets);
    spinners::InitialisationInterface{spinners_simulation_}.initialise(data.spinners, clock_);
    lasers::InitialisationInterface{lasers_simulation_}.initialise(data.lasers);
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
    SANDBOX_PROFILE_PHASE("LevelSim::advance");
    frame_events_.clear(clock_.get_completed_ticks());
    auto result{event_manager_.dispatch_tick_end(timers_, clock_, state_, points_)};
    if (state_ != LevelState::Running) {
        return result;
    }

    clock_.add_time(dt);

    while (clock_.try_tick()) {
        SANDBOX_PROFILE_SCOPE("LevelSim::advance tick");
        auto const tick_period{static_cast<float>(clock_.tick_period())};
        if (!player_ship_simulation_) {
            advance_tick<TickPlayerShipState::NotPresent>(tick_period);
        } else if (player_ship_simulation_->is_alive(entity_tables_.health)) {
            advance_tick<TickPlayerShipState::PresentAlive>(tick_period);
        } else {
            advance_tick<TickPlayerShipState::PresentDead>(tick_period);
        }

        frame_events_.ticks.push_back({frame_events_.deaths.num(),
                                       frame_events_.laser_impacts.num(),
                                       frame_events_.capital_changes.num(),
                                       frame_events_.turret_changes.num(),
                                       static_cast<std::uint32_t>(frame_events_.blasts.size())});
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
    {
        capital_ships::PreparationInterface capital_ships_phase{capital_ships_simulation_};
        fighters::PreparationInterface fighters_phase{fighters_simulation_};
        turrets::PreparationInterface turrets_phase{turrets_simulation_};
        spinners::PreparationInterface spinners_phase{spinners_simulation_};
        lasers::PreparationInterface lasers_phase{lasers_simulation_};

        SANDBOX_PROFILE_PHASE("Preparation");
        clock_.transition_to(SimulationPhase::Preparation);

        auto const previous_issued_counts{entity_ledger_.issued_counts()};
        auto const spawn_context{level_spawn_context()};
        event_manager_.dispatch_preparation(spawn_manager_, spawn_context);
        spawn_manager_.commit_carrier_launches(spawn_context);
        auto const spawn_missile = [&](ordnance::MissileLaunch const& launch) {
            auto const id{infrastructure_.spawn_missile(
                launch.team, launch.muzzle, {entity_tables_, entity_ledger_, clock_})};
            ordnance_.launch_missile(id, launch);
            return id;
        };
        for (auto const& launch : missile_platforms_.pending_launches()) {
            spawn_missile(launch);
        }

        if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
            auto& player{*player_ship_simulation_};
            for (auto presses{player.input_queue_.take_missile_presses()}; presses > 0; --presses) {
                if (auto const launch{player.press_missile(ordnance_)}) {
                    player.launched_missile_ = spawn_missile(*launch);
                }
            }
        }

        lasers_phase.commit_spawns({clock_});

        collect_spawn_candidates(previous_issued_counts);

        if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
            player::PreparationInterface{*player_ship_simulation_}.prepare_tick(
                tick_period, entity_tables_, clock_);
        } else if constexpr (PlayerState == TickPlayerShipState::PresentDead) {
            player_ship_simulation_->update_entity_lookup_table(entity_tables_, clock_);
        }
        capital_ships_phase.prepare_tick(entity_tables_, clock_);
        fighters_phase.prepare_tick(spawn_context.fighter_inputs);
        repair_craft_simulation_.publish(entity_tables_);
        infrastructure_.publish(entity_tables_);
        turrets_phase.prepare_tick(entity_tables_, clock_);
        spinners_phase.prepare_tick(tick_period, entity_tables_, clock_);

        refresh_spatial_index();
        economy_.prepare(read_access(), beams_.energy());
        if (!economy_.power_connections().empty()) {
            power_collision_.capture_starting_bounds(spatial_queries_,
                                                     entity_ledger_.issued_counts());
        }
        missile_platforms_.prepare(read_access(), tick_period);
    }

    {
        std::pmr::vector<lasers::LaserIndex> laser_removal_indices{&memory_manager_.tick_memory()};
        std::pmr::vector<EntityId> detonated_mines{&memory_manager_.tick_memory()};
        {
            FrameArray<std::uint32_t> fighter_fire_indices{&memory_manager_.tick_memory()};
            FrameArray<std::uint32_t> spinner_fire_indices{&memory_manager_.tick_memory()};

            {
                fighters::ThinkingInterface fighters_phase{fighters_simulation_};
                turrets::ThinkingInterface turrets_phase{turrets_simulation_};
                spinners::ThinkingInterface spinners_phase{spinners_simulation_};

                auto& phase_memory{memory_manager_.phase_memory()};
                FrameScratchScope scratch_scope{phase_memory};

                SANDBOX_PROFILE_PHASE("Thinking");
                clock_.transition_to(SimulationPhase::Thinking);

                task_manager_.allocate({
                    .level = read_access(),
                    .spatial = spatial_queries_,
                    .events = event_manager_,
                    .conditions = conditions_,
                    .entities = spawn_manager_.entity_ids(),
                    .executors = entity_tables_.executors,
                    .scratch_resource = phase_memory,
                    .ready_platforms = missile_platforms_.ready(),
                });

                spawn_manager_.queue_fighter_spawns(
                    tick_period,
                    entity_tables_.orientations,
                    entity_tables_.lookups.for_type(EntityType::CapitalShip).entries(),
                    spatial_queries_.local_entity_bounds());

                turrets::ThinkingInputs const turret_inputs{entity_tables_,
                                                            clock_,
                                                            spatial_queries_,
                                                            lasers_simulation_,
                                                            beams_,
                                                            phase_memory,
                                                            economy_};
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
                repair_craft_simulation_.think(
                    entity_tables_, task_manager_, capital_ships_simulation_.repair_ceiling());
                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player::ThinkingInterface{*player_ship_simulation_}.think(tick_period,
                                                                              frame_events_.player);
                }
                spinners_phase.think(tick_period);

                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player::ThinkingInterface{*player_ship_simulation_}.generate_fire_commands(
                        clock_.tick_period());
                }
                fighters_phase.generate_fire_commands(fighter_inputs);
                turrets_phase.generate_fire_commands(turret_inputs);
                spinners_phase.generate_fire_commands({spinner_fire_indices});
            }

            {
                fighters::ActionInterface fighters_phase{fighters_simulation_};
                spinners::ActionInterface spinners_phase{spinners_simulation_};
                lasers::ActionInterface lasers_phase{lasers_simulation_};
                auto& phase_memory{memory_manager_.phase_memory()};
                FrameScratchScope scratch_scope{phase_memory};

                SANDBOX_PROFILE_PHASE("Action");
                clock_.transition_to(SimulationPhase::Action);

                beams_.energy().apply_commands();
                beams_.simulate(
                    spatial_queries_, clock_.tick_rate().hz(), damage_queue_, phase_memory);
                {
                    lasers::ActionInputs const inputs{
                        frame_events_.laser_impacts,
                        tick_period,
                        damage_queue_,
                        spatial_queries_,
                        phase_memory,
                        laser_removal_indices,
                    };
                    lasers_phase.simulate(inputs);
                }

                Transform3d player_start{};
                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player_start = player_ship_simulation_->physical_state().transform;
                    player::ActionInputs const inputs{
                        tick_period, lasers_simulation_, frame_events_.player};
                    player::ActionInterface{*player_ship_simulation_}.apply_movement(inputs);
                }

                {
                    fighters::ActionInputs const fighter_inputs{
                        tick_period,
                        lasers_simulation_,
                        phase_memory,
                        fighter_fire_indices,
                        overlap_candidates_,
                    };
                    spinners::ActionInputs const spinner_inputs{lasers_simulation_,
                                                                spinner_fire_indices};
                    fighters_phase.apply_movement(fighter_inputs);
                    spinners_phase.apply_movement(spinner_inputs);
                }

                capital_ships::ActionInterface{capital_ships_simulation_}.apply_movement(
                    {tick_period,
                     entity_tables_,
                     frame_events_.capital_changes,
                     overlap_candidates_,
                     task_manager_.capital_cohesion(),
                     spatial_queries_.local_entity_bounds(),
                     spatial_queries_.grid_spec()});
                repair_craft_simulation_.apply_movement(tick_period,
                                                        entity_tables_,
                                                        spatial_queries_.local_entity_bounds(),
                                                        overlap_candidates_);
                economy_.act(read_access(), tick_period, entity_tables_, points_);
                missile_platforms_.aim_and_launch(
                    read_access(), entity_tables_, tick_period, task_manager_.missile_orders());
                ordnance_.guide_missiles(infrastructure_.ids(EntityType::Missile),
                                         tick_period,
                                         spatial_queries_,
                                         entity_tables_,
                                         damage_queue_,
                                         phase_memory);
                auto const transports{infrastructure_.ids(EntityType::Transport)};
                overlap_candidates_.insert(
                    overlap_candidates_.end(), transports.begin(), transports.end());
                integrate_motion(entity_tables_, tick_period);
                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    track_player_movement(player_ship_simulation_->unique_entity_id,
                                          player_start,
                                          player_ship_simulation_->physical_state().transform);
                }
                detect_and_handle_overlaps(phase_memory);
                power_collision_.damage_links(beams_.energy(),
                                              spatial_queries_,
                                              clock_.get_completed_ticks(),
                                              damage_queue_,
                                              phase_memory);
                ordnance_.resolve_blasts(spatial_queries_,
                                         entity_tables_,
                                         damage_queue_,
                                         frame_events_.blasts,
                                         detonated_mines,
                                         phase_memory);
            }
        }

        {
            capital_ships::ResolutionInterface capital_ships_phase{capital_ships_simulation_};
            fighters::ResolutionInterface fighters_phase{fighters_simulation_};
            turrets::ResolutionInterface turrets_phase{turrets_simulation_};
            auto& phase_memory{memory_manager_.phase_memory()};
            std::pmr::vector<std::uint32_t> fighter_removal_indices{&memory_manager_.tick_memory()};
            std::pmr::vector<std::uint32_t> capital_removal_indices{&memory_manager_.tick_memory()};
            std::pmr::vector<std::uint32_t> turret_removal_indices{&memory_manager_.tick_memory()};
            std::pmr::vector<std::uint32_t> repair_removal_indices{&memory_manager_.tick_memory()};

            SANDBOX_PROFILE_PHASE("Resolution");
            clock_.transition_to(SimulationPhase::Resolution);

            {
                FrameScratchScope scratch_scope{phase_memory};
                auto& deaths{frame_events_.deaths};
                auto const first_death{deaths.num()};

                damage_queue_.prepare(entity_tables_.lookups, &phase_memory);
                assert(std::ranges::all_of(damage_queue_.all_events().const_view().damage_amounts(),
                                           [](auto amount) { return amount >= 0; }));

                DamageResolution const damage{damage_queue_, entity_ledger_, relationships_};
                capital_ships::ResolutionInputs const capital_inputs{
                    entity_tables_, damage, capital_removal_indices, deaths};
                fighters::ResolutionInputs const fighter_inputs{
                    entity_tables_, damage, fighter_removal_indices, deaths};
                turrets::ResolutionInputs const turret_inputs{entity_tables_,
                                                              damage,
                                                              turret_removal_indices,
                                                              deaths,
                                                              beams_.results(),
                                                              clock_.tick_rate().hz(),
                                                              phase_memory};

                if constexpr (PlayerState == TickPlayerShipState::PresentAlive) {
                    player::ResolutionInputs const inputs{entity_tables_.health, damage, deaths};
                    player::ResolutionInterface{*player_ship_simulation_}.resolve_damage_events(
                        inputs);
                }
                capital_ships_phase.resolve_damage_events(capital_inputs);
                fighters_phase.resolve_damage_events(fighter_inputs);
                turrets_phase.resolve_damage_events(turret_inputs);
                infrastructure_.resolve(entity_tables_, damage, detonated_mines, deaths);
                repair_craft_simulation_.resolve(entity_tables_,
                                                 damage,
                                                 capital_ships_simulation_.repair_ceiling(),
                                                 repair_removal_indices,
                                                 deaths,
                                                 beams_.energy());

                {
                    SANDBOX_PROFILE_SCOPE("LevelSim::advance::publish_entity_deaths");
                    auto const count{deaths.num() - first_death};
                    ordnance_.collect_missile_deaths(deaths.const_view(first_death, count));
                    auto const tick{clock_.get_completed_ticks()};
                    entity_ledger_.record_deaths(deaths.const_view(first_death, count), tick);
                }

                // Evaluate final health and deaths before invalidating row mappings.
                conditions_.commit_latches();
                timers_.tick(1);
                assert(is_lookup_allowed(clock_));
                conditions_.evaluate({entity_ledger_,
                                      timers_,
                                      spawn_manager_.entity_ids(),
                                      spatial_queries_,
                                      entity_tables_.lookups,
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

                SANDBOX_PROFILE_PHASE("ResolutionCommit");
                clock_.transition_to(SimulationPhase::ResolutionCommit);
                fighters::ResolutionCommitInputs const fighter_inputs{
                    entity_tables_, clock_, fighter_removal_indices};
                capital_ships::ResolutionCommitInputs const capital_inputs{
                    entity_tables_, frame_events_.capital_changes, clock_, capital_removal_indices};
                turrets::ResolutionCommitInputs const turret_inputs{entity_tables_,
                                                                    frame_events_.turret_changes,
                                                                    clock_,
                                                                    turret_removal_indices,
                                                                    beams_.energy()};

                capital_ships_commit.remove_entities(capital_inputs);
                fighters_commit.remove_entities(fighter_inputs);
                turrets_commit.remove_entities(turret_inputs);
                repair_craft_simulation_.remove_entities(entity_tables_, repair_removal_indices);
                infrastructure_.remove_entities(entity_tables_);
                lasers_commit.cleanup_entities({laser_removal_indices, clock_});
                beams_.energy().apply_commands();
            }

            capital_ships_commit.finish_action();
            fighters_commit.finish_action();
            turrets_commit.finish_action();
            lasers_commit.finish_action();
            clock_.complete_tick();
            damage_queue_.reset();
        }
    }
    profiling::plot("Sandbox/AliveEntityCount", entity_ledger_.count_alive());
    memory_manager_.finish_tick();
}

/* **************************************** */
// Spatial queries and collision damage
/* **************************************** */

void LevelSim::refresh_spatial_index() {
    if (player_ship_simulation_) {
        entity_tables_.gather_motion(EntityType::PlayerShip,
                                     {&player_ship_simulation_->unique_entity_id, 1});
    }
    for (auto type : entity_type_infrastructure_values) {
        entity_tables_.gather_motion(type, infrastructure_.ids(type));
    }
    entity_tables_.gather_motion(EntityType::CapitalShip,
                                 capital_ships_simulation_.get_entities().entity_ids());
    entity_tables_.gather_motion(EntityType::Fighter, fighters_simulation_.entities().entity_ids());
    entity_tables_.gather_motion(EntityType::RepairCraft,
                                 repair_craft_simulation_.get_entities().entity_ids());
    entity_tables_.gather_motion(EntityType::Turret,
                                 turrets_simulation_.get_entities().entity_ids());
    entity_tables_.gather_motion(EntityType::TubeSpinner,
                                 spinners_simulation_.get_entities().entity_ids());
    spatial_queries_.refresh_spatial_index(read_access());
}
void LevelSim::collect_spawn_candidates(EntityTypeSizes const& previous_issued_counts) {
    auto const& issued_counts{entity_ledger_.issued_counts()};
    overlap_candidates_.clear();
    for (auto const type : EnumTraits<EntityType>::values) {
        if (type == EntityType::PlayerShip || type == EntityType::TubeSpinner) {
            continue;
        }
        auto const end{issued_counts[type]};
        auto const first{type == EntityType::Mine && clock_.get_completed_ticks() == SimTick{}
                             ? 0u
                             : previous_issued_counts[type]};
        for (auto index{first}; index < end; ++index) {
            overlap_candidates_.emplace_back(index, type);
        }
    }
}
void LevelSim::track_player_movement(EntityId const player,
                                     Transform3d const& before,
                                     Transform3d const& after) {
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

    SANDBOX_PROFILE_PHASE("Refresh spatial index and detect overlaps");

    refresh_spatial_index();

    collision::EntityEntityOverlaps entity_overlaps{scratch};
    collision::EntityStaticOverlaps static_overlaps{scratch};
    spatial_queries_.detect_overlaps(
        entity_tables_.lookups, overlap_candidates_, entity_overlaps, static_overlaps, &scratch);
    collision::DetectedOverlapsView const contacts{entity_overlaps.const_view(),
                                                   static_overlaps.const_view()};
    ordnance_.collect_contacts(contacts);
    overlap_handler_.handle(contacts, damage_queue_);
}

} // namespace ioj::sim
