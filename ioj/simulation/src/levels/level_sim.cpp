#include <ioj/sim/levels/level_sim.h>

#include <ioj/frame_array.h>
#include <ioj/parallel_for.h>
#include <ioj/require.h>
#include <ioj/sim/capital_ships/phase_interface.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/fighters/phase_interface.h>
#include <ioj/sim/lasers/phase_interface.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/player/phase_interface.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/tasks/task_allocation_context.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/turrets/phase_interface.h>
#include <ioj/vector_views.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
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

LevelSim::LevelSim(LevelSimInitData&& data, std::pmr::memory_resource& memory,
                   std::optional<LevelResult>& tick_zero_end_result,
                   std::uint32_t const worker_count)
    : clock_{data.clock_settings}
    , memory_manager_{
          memory,
          data.tick_memory_capacity_bytes,
          data.phase_memory_capacity_bytes,
      }
    , tick_scratch_{worker_count}
    , phase_scratch_{worker_count}
    , frame_events_{memory_manager_.level_memory()}
    , explosions_{memory_manager_.level_memory()}
    , missiles_{memory_manager_.level_memory(), static_cast<std::uint32_t>(data.entity_limits.missiles.get()), data.missiles, clock_}
    , mines_{memory_manager_.level_memory()}
    , entity_tables_{memory_manager_.level_memory(),data.entity_limits}
    , spatial_queries_{data.collision.grid_spec, data.collision.entity_bounds, memory_manager_.level_memory()}
    , damage_per_overlap_detection_{data.collision.overlap_response.damage_per_overlap_detection}
    , lasers_simulation_{static_cast<std::uint32_t>(data.entity_limits.fighters.get()) +
                         static_cast<std::uint32_t>(data.entity_limits.turrets.get()) + 2}
    , fighters_simulation_{memory_manager_.level_memory(), static_cast<std::uint32_t>(data.entity_limits.fighters.get())}
    , capital_ships_simulation_{memory_manager_.level_memory(), static_cast<std::uint32_t>(data.entity_limits.capital_ships.get())}
    , turrets_simulation_{memory_manager_.level_memory(), static_cast<std::uint32_t>(data.entity_limits.turrets.get())}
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

    initialise_subsystems(data);

    spawn_manager_.initialise(event_manager_.spawn_count() +
                              static_cast<std::uint32_t>(player_ship_simulation_.has_value()));
    if (data.player_entity_ref.is_valid()) {
        spawn_manager_.set_entity_id(data.player_entity_ref,
                                     player_ship_simulation_->unique_entity_id);
    }

    event_manager_.dispatch_preparation(spawn_manager_, level_spawn_context());

    spatial_queries_.refresh_spatial_index(entity_tables_);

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
            *data.player, entity_ledger_, entity_tables_, clock_, data.missiles.fire_cooldown);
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
        advance_tick(tick_period);

        auto const explosions{frame_events_.explosions.size()};
        require(explosions <= std::numeric_limits<std::uint32_t>::max(),
                "Explosion event count overflow");
        frame_events_.ticks.push_back({frame_events_.deaths.size(),
                                       frame_events_.laser_impacts.size(),
                                       frame_events_.capital_changes.size(),
                                       frame_events_.turret_changes.size(),
                                       static_cast<std::uint32_t>(explosions)});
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
    auto* const ship{player_ship_simulation_ && player_ship_simulation_->is_alive(entity_tables_)
                         ? &*player_ship_simulation_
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

        missiles_.commit_launches(entity_ledger_, entity_tables_);
        lasers_phase.commit_spawns({clock_});

        if (ship) {
            player::PreparationInterface{*ship}.prepare_tick(tick_period);
        }
        fighters_phase.prepare_tick();
        turrets_phase.prepare_tick();
    }

    {
        std::pmr::vector<lasers::LaserIndex> laser_removals{&memory_manager_.tick_memory()};
        {
            FrameArray<EntityId> fighter_fire_ids{&memory_manager_.tick_memory()};

            {
                fighters::ThinkingInterface fighters_phase{fighters_simulation_};
                turrets::ThinkingInterface turrets_phase{turrets_simulation_};

                auto& phase_memory{memory_manager_.phase_memory()};
                FrameScratchScope scratch_scope{phase_memory};

                SANDBOX_PROFILE_SCOPE("Thinking");
                clock_.transition_to(SimulationPhase::Thinking);

                auto& phase_coordinator{phase_scratch_.coordinator()};
                task_manager_.allocate({
                    .level = read_access(),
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
                xs.set_num(fighter_count);
                ys.set_num(fighter_count);
                zs.set_num(fighter_count);
                Vec3fView<false> const local_locations{
                    fighter_count, xs.data(), ys.data(), zs.data()};
                for (std::uint32_t row{}; row < fighter_count; ++row) {
                    local_locations.set(row,
                                        shared_locations[shared_rows[fighter_ids[row].index()]]);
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
                    player::ThinkingInterface{*ship}.think(
                        tick_period, entity_tables_, frame_events_.player);
                }
                entity_tables_.update_orientations();
                fighters_phase.generate_fire_commands(fighter_inputs);
                turrets_phase.generate_fire_commands(turret_inputs);
            }
            phase_scratch_.reset();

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
                        entity_tables_,
                        phase_scratch_.coordinator(),
                        laser_removals,
                    };
                    lasers_phase.simulate(inputs);
                    explosions_.resolve(spatial_queries_, damage_queue_, frame_events_.explosions);
                }

                if (ship) {
                    player::ActionInputs const inputs{
                        lasers_simulation_, missiles_, entity_tables_, tick_period};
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

                detect_and_handle_overlaps(phase_memory);
                missiles_.expire(damage_queue_);
            }
            phase_scratch_.reset();
        }

        {
            auto& phase_memory{memory_manager_.phase_memory()};
            auto removals{make_enum_array<EntityType>(
                [&] { return std::pmr::vector<EntityId>{&memory_manager_.tick_memory()}; })};

            SANDBOX_PROFILE_SCOPE("Resolution");
            clock_.transition_to(SimulationPhase::Resolution);

            {
                FrameScratchScope scratch_scope{phase_memory};
                resolve_damage(ship, removals);
                if (!removals[EntityType::Fighter].empty()) {
                    task_manager_.unregister_dead_fighters(entity_ledger_);
                }

                // Evaluate final health and deaths before retirement.
                conditions_.commit_latches();
                timers_.tick(1);
                assert(is_lookup_allowed(clock_));
                conditions_.evaluate({entity_ledger_,
                                      timers_,
                                      spawn_manager_.entity_ids(),
                                      entity_tables_,
                                      phase_scratch_.coordinator()});
                event_manager_.collect_ready(conditions_);
            }
            phase_scratch_.reset();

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
                    entity_tables_, clock_, removals[EntityType::Fighter]};
                capital_ships::ResolutionCommitInputs const capital_inputs{
                    entity_tables_,
                    frame_events_.capital_changes,
                    clock_,
                    removals[EntityType::CapitalShip]};
                turrets::ResolutionCommitInputs const turret_inputs{entity_tables_,
                                                                    frame_events_.turret_changes,
                                                                    clock_,
                                                                    removals[EntityType::Turret]};

                auto const& player_removals{removals[EntityType::PlayerShip]};
                if (!player_removals.empty()) {
                    ship->retire(entity_tables_, player_removals);
                }
                capital_ships_commit.remove_entities(capital_inputs);
                fighters_commit.remove_entities(fighter_inputs);
                turrets_commit.remove_entities(turret_inputs);
                lasers_commit.cleanup_instances({laser_removals, clock_});
                missiles_.commit_removals(entity_tables_, removals[EntityType::Missile]);
                mines_.commit_removals(entity_tables_, removals[EntityType::Mine]);
            }
            phase_scratch_.reset();

            capital_ships_commit.finish_action();
            fighters_commit.finish_action();
            turrets_commit.finish_action();
            lasers_commit.finish_action();
            clock_.complete_tick();
            damage_queue_.reset();
        }
    }
    tick_scratch_.reset();
    memory_manager_.tick_memory().reset();
}

void LevelSim::resolve_damage(player::Sim* const ship, Removals& removals) {
    SANDBOX_PROFILE_SCOPE("LevelSim::resolve_damage");
    auto const& teams{entity_tables_.teams()};
    auto const tick{clock_.get_completed_ticks()};

    auto const record_death{[&](EntityId victim, EntityId instigator, std::uint32_t row) {
        auto const type{victim.entity_type()};
        auto const location{entity_tables_.locations(type)[row]};
        auto const killer{type == EntityType::Mine ? EntityId{} : instigator};
        entity_ledger_.record_death(teams, victim, killer, location, tick, frame_events_.deaths);
        removals[type].push_back(victim);

        switch (type) {
            case EntityType::Mine:
                explosions_.enqueue({location, BlastKind::Mine});
                break;
            case EntityType::Missile:
                explosions_.enqueue({location, BlastKind::Missile, missiles_.launcher_id(victim)});
                break;
            default:
                break;
        }
    }};

    if (ship) {
        ship->apply_health_changes(entity_tables_);
        if (!ship->is_alive(entity_tables_)) {
            record_death(ship->unique_entity_id, {}, 0);
        }
    }

    auto const& events{damage_queue_.all_events()};
    auto const ids{events.damaged_entities()};
    auto const amounts{events.damage_amounts()};
    auto const instigators{events.instigators()};
    auto const rows{entity_tables_.rows()};
    auto& healths{entity_tables_.healths()};
    auto const count{events.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const amount{amounts[i]};
        assert(amount >= 0);
        if (amount == 0) {
            continue;
        }

        auto const id{ids[i]};
        assert(is_entity_identity_offset(id));
        if (!entity_ledger_.is_valid_unique_id(id)) {
            continue;
        }

        auto const row{rows[entity_identity_offsets[id.entity_type()] + id.index()]};
        if (row == EntityTables::missing_row || entity_ledger_.life_state(id) != LifeState::Alive) {
            continue;
        }

        if (is_health_bearing(id.entity_type())) {
            auto& health{healths[id]};
            health.set_value(health.value() - amount);
            if (is_alive(health)) {
                continue;
            }
        }

        record_death(id, instigators[i], row);
    }
}

/* **************************************** */
// Spatial queries and collision damage
/* **************************************** */

void LevelSim::detect_and_handle_overlaps(FrameMemoryResource& scratch) {
    assert(is_lookup_allowed(clock_));

    SANDBOX_PROFILE_SCOPE("Refresh spatial index and detect overlaps");

    spatial_queries_.refresh_spatial_index(entity_tables_);

    FrameArray<OverlapEntryCount> counts{&scratch};
    spatial_queries_.detect_overlaps(counts);

    auto const ids{spatial_queries_.entity_collision_bounds().entity_ids()};
    auto const entity_count{counts.num()};
    for (EntityAabbRow row{}; row < entity_count; ++row) {
        auto const count{counts[row]};
        if (count != 0) {
            auto const damage{std::int64_t{damage_per_overlap_detection_} * count};
            auto const capped{std::min<std::int64_t>(damage, INT32_MAX)};
            damage_queue_.add(ids[row], static_cast<Health::value_type>(capped), {});
        }
    }
}

} // namespace ioj::sim
