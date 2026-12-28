#include "ioj/sim/fighters/sim.h"

#include <ioj/countdown.h>
#include <ioj/frame_array.h>
#include <ioj/periodic_tick_countdown.h>
#include <ioj/projectile_intercept.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_scratch.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_query_scratch.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/fighters/fighter_projections.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/tick_countdown.h>
#include <ioj/vector_math.h>
#include <ioj/vector_operations.h>
#include <ioj/vector_views.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>

namespace ioj::sim::fighters {

static auto is_instruction_complete(tasks::Instruction const instruction,
                                    std::span<std::uint32_t const> rows) -> bool {
    switch (instruction.kind()) {
        case tasks::InstructionKind::Idle:
        case tasks::InstructionKind::MoveTo:
        case tasks::InstructionKind::Jump:
            // TODO: Check MoveTo arrival; keep Idle incomplete.
            return false;
        case tasks::InstructionKind::Kill:
            return !contains_entity(rows, instruction.kill());
        default:
            assert(false && "Invalid instruction kind");
            break;
    }
    return false;
}

static void advance_instruction(tasks::InstructionHandle& instruction) {
    instruction = tasks::InstructionHandle{instruction.index() + 1};
}

static void publish_navigation_counters(NavigationCounters const& counters) {
    profiling::plot("Sandbox/FightersAvoiding", counters.avoiding_fighter_count);
    profiling::plot("Sandbox/FighterNavigationTraces", counters.hard_trace_count);
    profiling::plot("Sandbox/FightersSeparating", counters.separating_fighter_count);
    profiling::plot("Sandbox/FighterSeparationQueries", counters.separation_query_count);
    profiling::plot("Sandbox/FighterSeparationCandidates", counters.separation_candidate_count);
    profiling::plot("Sandbox/FighterDenseDirectionSelections",
                    counters.dense_direction_selection_count);
    profiling::plot("Sandbox/FighterSteeringMemory", counters.separating_fighter_count);
    profiling::plot("Sandbox/FighterNavigationClear", counters.clear_risk_count);
    profiling::plot("Sandbox/FighterNavigationNearby", counters.nearby_risk_count);
    profiling::plot("Sandbox/FighterNavigationActive", counters.active_risk_count);
    profiling::plot("Sandbox/FighterNavigationImmediate", counters.immediate_risk_count);
}

/* **************************************** */
// Configuration
/* **************************************** */
// Level initialisation
void Sim::initialise(FighterSimConfig const& new_config,
                     float fire_point_distance,
                     SimClock const& clock) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::initialise");
    config_ = RuntimeConfig{new_config, fire_point_distance, clock};
    profiling::plot("Sandbox/FighterCount", 0);
    publish_navigation_counters({});
    attack_cleaner_ = 0;
    assert(config_.fire_point_distance >= 0.f);
}

/* **************************************** */
// Sim phases
/* **************************************** */
// Preparation
auto Sim::spawn(FighterSpawnQueue const& spawns,
                std::uint32_t const first,
                std::uint32_t const count,
                PreparationInputs const inputs) -> std::span<EntityId const> {
    assert(is_preparation_mutation_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("fighters::Sim::spawn");

    assert(first <= spawns.size() && count <= spawns.size() - first);
    auto const available{inputs.entity_tables.available(EntityType::Fighter, inputs.ledger)};
    auto const n_new{std::min(count, available)};
    if (!n_new) {
        return {};
    }

    entities_.reserve(entities_.size() + n_new);
    auto const first_row{entities_.unchecked_add_uninitialised(n_new)};
    auto const origins{locations(spawns).slice(first, n_new)};
    copy_vectors(desired_move_locations(entities_).slice(first_row, n_new), origins);

    auto const navigation_period{config_.navigation_tick_periods[NavigationRiskTier::Nearby]};
    std::fill_n(entities_.navigation_risk_tiers(first_row),
                n_new,
                NavigationRiskCode{
                    static_cast<NavigationRiskCode::value_type>(NavigationRiskTier::Nearby)});
    std::fill_n(
        entities_.navigation_lower_risk_scan_counts(first_row), n_new, NavigationScanCount{});
    std::fill_n(entities_.avoidance_choice_indices(first_row),
                n_new,
                AvoidanceChoice{AvoidanceChoice::direct_movement});
    std::fill_n(entities_.avoidance_clear_scan_counts(first_row), n_new, NavigationScanCount{});
    std::fill_n(
        entities_.navigation_update_countdowns_periods(first_row), n_new, navigation_period);
    std::fill_n(
        entities_.navigation_update_countdowns_remaining_ticks(first_row), n_new, std::int16_t{});
    std::fill_n(entities_.separation_steering_xs(first_row), n_new, 0.f);
    std::fill_n(entities_.separation_steering_ys(first_row), n_new, 0.f);
    std::fill_n(entities_.separation_steering_zs(first_row), n_new, 0.f);

    std::fill_n(entities_.attack_cooldowns(first_row), n_new, std::int16_t{});
    std::fill_n(entities_.target_ids(first_row), n_new, EntityId{});

    auto const refs{spawns.entity_indices(first)};
    auto const launched{entities_.carrier_launched(first_row)};
    auto const teams{std::span{spawns.teams(first), n_new}};
    for (std::uint32_t row{}; row < n_new; ++row) {
        launched[row] = !refs[row].is_valid();
        live_carrier_fighters_[teams[row]] += launched[row];
    }

    auto const entity_ids{std::span{entities_.entity_ids(first_row), n_new}};
    inputs.ledger.record_spawns(
        inputs.entity_tables.teams(), EntityType::Fighter, teams, entity_ids);
    inputs.entity_tables.append(
        EntityType::Fighter, entity_ids.front().index(), n_new, config_.settings.health);
    local_rows_.append(entity_ids, first_row);

    auto& motion{inputs.entity_tables.motion(EntityType::Fighter)};
    copy_vectors(locations(motion).slice(first_row, n_new), origins);
    std::fill_n(motion.velocities_xs(first_row), n_new, 0.f);
    std::fill_n(motion.velocities_ys(first_row), n_new, 0.f);
    std::fill_n(motion.velocities_zs(first_row), n_new, 0.f);

    auto& rotations{inputs.entity_tables.turning(EntityType::Fighter)};
    auto const fraction{std::min(1.f,
                                 config_.settings.turn_speed_unitless *
                                     static_cast<float>(inputs.clock.tick_period()))};
    std::fill_n(rotations.fractions(first_row), n_new, fraction);

    auto const current{sim::current(rotations).slice(first_row, n_new)};
    auto const desired{sim::desired(rotations).slice(first_row, n_new)};
    auto const directions{sim::directions(spawns).slice(first, n_new)};
    for (std::uint32_t i{}; i < n_new; ++i) {
        auto const orientation{quaternion_from_forward(safe_normal(directions[i]))};
        current.set(i, orientation);
        desired.set(i, orientation);
    }

    inputs.entity_tables.executors().initialise_entities<EntityType::Fighter>(entity_ids);

    for (std::uint32_t run_begin{}; run_begin < n_new;) {
        auto const team{teams[run_begin]};
        auto end{run_begin + 1};
        while (end < n_new && teams[end] == team) {
            ++end;
        }

        // register this run of same-team fighters.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        inputs.task_manager.register_entities(team, entity_ids.subspan(run_begin, end - run_begin));
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        run_begin = end;
    }

    make_deterministic_biases(entity_ids,
                              {entities_.integral_biases(first_row), n_new},
                              {entities_.float_biases(first_row), n_new});
    return entity_ids;
}
void Sim::prepare_tick() {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::prepare_tick");

    auto const count{entities_.size()};
    tick_periodic_countdowns<std::int16_t>(
        {entities_.navigation_update_countdowns_remaining_ticks(), count});
    tick_countdowns<std::int16_t>({entities_.attack_cooldowns(), count}, attack_cleaner_, 16384);
}

// Thinking
void Sim::think(ThinkingInputs const inputs) {
    assert(is_lookup_allowed(inputs.clock));

    SANDBOX_PROFILE_SCOPE("fighters::Sim::think");
    plan_instructions(inputs);
    refresh_target_data(inputs);
    plan_attack_positions(inputs.locations);
    plan_movement(inputs);
}
void Sim::plan_instructions(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::plan_instructions");
    auto& manager{inputs.task_manager};
    auto const rows{inputs.entity_tables.rows()};
    auto const teams{inputs.entity_tables.teams().values(EntityType::Fighter)};
    auto const executors{inputs.entity_tables.executors().view<EntityType::Fighter>()};
    auto const entity_ids{entities_.entity_ids()};
    auto const target_ids{entities_.target_ids()};

    auto const count{entities_.size()};
    for (std::uint32_t row{}; row < count; ++row) {
        if (target_ids[row].is_valid() && !contains_entity(rows, target_ids[row])) {
            target_ids[row] = {};
        }

        auto const id{entity_ids[row]};
        auto const index{id.index()};
        auto const pending_task{executors.pending_tasks[index]};

        if (pending_task.is_valid()) {
            change_task(row, pending_task, inputs);
            continue;
        }

        auto& current_instruction{executors.current_instructions[index]};
        auto const instruction{manager.instruction(current_instruction)};
        if (is_instruction_complete(instruction, rows)) {
            clear_task_intent(row, inputs.locations);
            advance_instruction(current_instruction);
            continue;
        }

        switch (instruction.kind()) {
            using enum tasks::InstructionKind;
            case Idle:
            case MoveTo:
                // TODO: Plan MoveTo movement.
                break;
            case Kill:
                target_ids[row] = instruction.kill();
                break;
            case Jump:
                clear_task_intent(row, inputs.locations);
                current_instruction = instruction.jump();
                if (current_instruction == tasks::TaskManager::idle_instruction) {
                    manager.finish_task(teams[index], id);
                }
                break;
            default:
                assert(false && "Invalid instruction kind");
                break;
        }
    }
}
void Sim::change_task(std::uint32_t const row,
                      tasks::TaskId const task,
                      ThinkingInputs const inputs) {
    clear_task_intent(row, inputs.locations);

    auto const executors{inputs.entity_tables.executors().view<EntityType::Fighter>()};
    auto const index{entities_.entity_ids()[row].index()};
    executors.current_instructions[index] = inputs.task_manager.first_instruction(task);
    executors.pending_tasks[index] = {};
}
void Sim::clear_task_intent(std::uint32_t const row, Vec3fView<true> locations) {
    auto const destinations{sim::desired_move_locations(entities_)};
    entities_.target_ids()[row] = {};
    destinations.set(row, locations[row]);
}
void Sim::plan_attack_positions(Vec3fView<true> locations) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::plan_attack_positions");
    auto const target_ids{entities_.target_ids()};
    auto const target_locations{sim::target_locations(entities_)};
    auto const destinations{sim::desired_move_locations(entities_)};
    auto const laser_range{config_.settings.laser.max_distance.get()};
    auto const band{config_.settings.attack_distance_band.get()};
    auto const minimum_distance{laser_range * band.minimum_ratio};
    auto const desired_distance{laser_range * band.desired_ratio};
    auto const maximum_distance{laser_range * band.maximum_ratio};
    auto const count{entities_.size()};

    for (std::uint32_t row{}; row < count; ++row) {
        if (!target_ids[row].is_valid()) {
            continue;
        }

        auto const target_location{target_locations[row]};
        auto const destination_distance{size(target_location - destinations[row])};
        if (destination_distance >= minimum_distance && destination_distance <= maximum_distance) {
            continue;
        }

        auto const direction{safe_normal(target_location - locations[row])};
        destinations.set(row, target_location - direction * desired_distance);
    }
}
void Sim::plan_movement(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::plan_movement");
    auto const count{entities_.size()};
    if (count == 0) {
        publish_navigation_counters({});
        return;
    }

    auto const locations{inputs.locations};
    auto const destinations{sim::desired_move_locations(entities_)};
    auto const movement_directions{sim::movement_directions(entities_)};
    {
        SANDBOX_PROFILE_SCOPE("Fighter movement directions");
        native_math::direction_and_distance(movement_directions.xs(),
                                            movement_directions.ys(),
                                            movement_directions.zs(),
                                            entities_.move_distances(),
                                            locations.xs(),
                                            locations.ys(),
                                            locations.zs(),
                                            destinations.xs(),
                                            destinations.ys(),
                                            destinations.zs(),
                                            count);
    }
    update_navigation_steering(inputs);

    auto const& targets{entities_};
    auto const target_locations{sim::target_locations(targets)};
    auto const target_velocities{sim::target_velocities(targets)};
    auto const intercept_times{entities_.intercept_times()};
    {
        SANDBOX_PROFILE_SCOPE("Fighter intercept times");
        ::ioj::detail::solve_intercept_times_soa_loop::solve_intercept_times(
            intercept_times,
            locations,
            target_locations,
            target_velocities,
            config_.settings.laser.projectile_speed);
    }

    auto const dt{static_cast<float>(inputs.clock.tick_period())};

    auto const target_ids{entities_.target_ids()};
    auto const choices{entities_.avoidance_choice_indices()};
    auto const desired_aim{sim::desired_aiming_directions(entities_)};
    auto& rotations{inputs.entity_tables.turning(EntityType::Fighter)};
    auto const desired{sim::desired(rotations)};
    auto const current{sim::current(rotations)};
    auto const velocities{sim::velocities(inputs.entity_tables.motion(EntityType::Fighter))};
    auto const move_distances{entities_.move_distances()};
    auto const max_move_distance{config_.settings.speed * dt};
    auto const target_distance_sq{entities_.target_distance_sq()};
    auto const ids{entities_.entity_ids()};
    auto const rows{inputs.entity_tables.rows(EntityType::Fighter)};
    {
        SANDBOX_PROFILE_SCOPE("Fighter aim and velocity");
        for (std::uint32_t index{}; index < count; ++index) {
            auto const shared_row{rows[ids[index].index()]};
            auto const orientation{current[shared_row]};
            auto const current_aim{rotate_vector(orientation, Vector3f{1.f, 0.f, 0.f})};
            auto desired_direction{current_aim};
            if (target_ids[index].is_valid()) {
                auto const intercept{target_locations[index] +
                                     target_velocities[index] * intercept_times[index]};
                desired_direction = safe_normal(intercept - locations[index]);
            } else if (move_distances[index] > 0.f) {
                desired_direction = movement_directions[index];
            }
            desired_aim.set(index, desired_direction);
            if (is_avoidance_direction_choice(choices[index].value())) {
                desired_direction = movement_directions[index];
            }
            auto const desired_orientation{desired_direction == Vector3f{} ||
                                                   desired_direction == current_aim
                                               ? orientation
                                               : quaternion_from_forward(desired_direction)};
            desired.set(shared_row, desired_orientation);
            move_distances[index] = std::min(move_distances[index], max_move_distance);
            velocities.set(shared_row, movement_directions[index] * (move_distances[index] / dt));
            auto const next_location{locations[index] +
                                     movement_directions[index] * move_distances[index]};
            target_distance_sq[index] = size_squared(next_location - target_locations[index]);
        }
    }
}
void Sim::generate_fire_commands(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::generate_fire_commands");
    handle_firing(inputs);
}

// Action
void Sim::emit_fire_commands(ActionInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::emit_fire_commands");
    auto const pending_fire_ids{inputs.pending_fire_ids};
    auto const fire_count{static_cast<std::uint32_t>(pending_fire_ids.size())};
    auto const [requests, first] = inputs.laser_simulation.append_spawn_requests(fire_count);
    auto const laser_locations{sim::locations(requests).slice(first, fire_count)};
    auto const laser_rotations{sim::rotations(requests).slice(first, fire_count)};
    auto const laser_velocities{sim::base_velocities(requests).slice(first, fire_count)};
    auto const laser_ids{requests.instigator_ids(first)};
    auto const laser_sources{requests.sources(first)};
    std::fill_n(requests.damages(first), fire_count, config_.settings.laser.damage);
    std::fill_n(requests.speeds(first), fire_count, config_.settings.laser.projectile_speed);
    std::fill_n(requests.max_distances(first), fire_count, config_.settings.laser.max_distance);

    auto const rows{inputs.entity_tables.rows(EntityType::Fighter)};
    auto const teams{inputs.entity_tables.teams().values(EntityType::Fighter)};
    auto const& motion{inputs.entity_tables.motion(EntityType::Fighter)};
    auto const locations{sim::locations(motion)};
    auto const velocities{sim::velocities(motion)};
    auto const orientations{inputs.entity_tables.orientations(EntityType::Fighter)};
    for (std::uint32_t row{}; row < fire_count; ++row) {
        auto const id{pending_fire_ids[row]};
        auto const source{rows[id.index()]};
        auto const orientation{orientations[source]};
        auto const direction{rotate_vector(orientation, Vector3f{1.f, 0.f, 0.f})};
        laser_locations.set(row, locations[source] + direction * config_.fire_point_distance);
        laser_rotations.set(row, orientation);
        laser_velocities.set(row, velocities[source]);
        laser_ids[row] = id;
        laser_sources[row] = {teams[id.index()], EntityType::Fighter};
    }
}

// ResolutionCommit
void Sim::remove_entities(ResolutionCommitInputs const inputs) {
    assert(is_removal_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("fighters::Sim::remove_entities");

    remove_dead_entities(inputs);
}
void Sim::finish_action() {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::finish_action");
    profiling::plot("Sandbox/FighterCount", num_instances());
}

/* **************************************** */
// Movement
/* **************************************** */
void Sim::update_navigation_steering(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::update_navigation_steering");

    auto const clearance{inputs.collision_radius + config_.settings.avoidance_clearance_buffer};
    auto const speed{config_.settings.speed};
    auto const scan_distance{
        std::max(speed * config_.navigation_lookahead_time, inputs.collision_radius * 2.f)};
    auto const active_update_interval{static_cast<float>(
        config_.navigation_tick_periods[NavigationRiskTier::Active] * inputs.clock.tick_period())};
    // Partial progress must leave room until the next active scan, including its margin.
    auto const safe_progress_distance{speed * (active_update_interval * 1.25f)};
    NavigationScratch scratch{&inputs.scratch_resource};

    // Only expired countdowns observe the world. Held steering is applied to every mover.
    collect_navigation_updates(scratch);
    update_separation_observations(scratch, inputs);
    apply_separation_steering();

    // Hard sweeps have final authority over the traffic-biased preferred direction.
    scan_preferred_navigation(scratch, clearance, scan_distance, inputs);
    scan_alternative_navigation(scratch, clearance, scan_distance, inputs);
    select_navigation_alternatives(scratch, safe_progress_distance, inputs.locations);
    apply_navigation_choices(scratch);
    publish_navigation_counters(scratch.counters);
}
void Sim::collect_navigation_updates(NavigationScratch& scratch) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::collect_navigation_updates");

    auto const count{entities_.size()};
    PeriodicTickCountdownView<std::int16_t> const countdowns{
        {entities_.navigation_update_countdowns_remaining_ticks(), count},
        {entities_.navigation_update_countdowns_periods(), count}};
    scratch.ready_fighter_indices.reserve(count);
    scratch.observed_risk_tiers.set_num(count);

    auto const move_distances{entities_.move_distances()};
    for (std::uint32_t index{}; index < count; ++index) {
        if (move_distances[index] <= 0.f) {
            continue;
        }

        auto const element{static_cast<std::size_t>(index)};
        if (!countdowns.try_consume(element)) {
            continue;
        }

        scratch.ready_fighter_indices.add(index);
        scratch.observed_risk_tiers[index] = static_cast<std::uint8_t>(NavigationRiskTier::Clear);
    }
}
void Sim::update_separation_observations(NavigationScratch& scratch, ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::update_separation_observations");

    // Fixed capacity bounds scoring work and keeps neighbour storage off the heap.
    std::array<EntityId, max_separation_neighbours_> nearby_fighters;
    std::array<SeparationNeighbour, max_separation_neighbours_> neighbours;
    auto const separation_radius{config_.settings.separation_radius};
    auto const immediate_distance{inputs.collision_radius * 2.f};
    auto const close_distance{std::max(separation_radius * 0.5f, immediate_distance)};
    auto const immediate_distance_sq{immediate_distance * immediate_distance};
    auto const close_distance_sq{close_distance * close_distance};

    auto const movement_directions{sim::movement_directions(entities_)};
    auto const move_distances{entities_.move_distances()};
    auto const separation_steering{sim::separation_steering(entities_)};
    auto const choices{entities_.avoidance_choice_indices()};
    auto const clear_scan_counts{entities_.avoidance_clear_scan_counts()};
    auto const locations{inputs.locations};
    auto const entity_ids{entities_.entity_ids()};
    auto const risk_tiers{entities_.navigation_risk_tiers()};
    auto const integral_biases{entities_.integral_biases()};
    auto const float_biases{entities_.float_biases()};

    for (auto const fighter_index : scratch.ready_fighter_indices) {
        auto const goal_direction{movement_directions[fighter_index]};
        auto const move_distance{move_distances[fighter_index]};
        if (native_math::is_nearly_zero(
                goal_direction.x(), goal_direction.y(), goal_direction.z(), 1.e-4f) ||
            move_distance <= 0.f) {
            separation_steering.set(fighter_index, Vector3f{});
            choices[fighter_index] = AvoidanceChoice{AvoidanceChoice::direct_movement};
            clear_scan_counts[fighter_index] = NavigationScanCount{};
            continue;
        }

        auto const fighter_location{locations[fighter_index]};
        auto const fighter_id{entity_ids[fighter_index]};
        auto const n_nearby{
            inputs.spatial_query_manager.collect_entities_of_type_in_range(inputs.entity_tables,
                                                                           fighter_location,
                                                                           EntityType::Fighter,
                                                                           separation_radius,
                                                                           fighter_id,
                                                                           nearby_fighters)};
        ++scratch.counters.separation_query_count;
        scratch.counters.separation_candidate_count += n_nearby;

        for (std::uint32_t index{}; index < n_nearby; ++index) {
            auto const id{nearby_fighters[index]};
            neighbours[index] = {id, locations[local_rows_[id]]};
        }

        auto const previous_memory{separation_steering[fighter_index]};
        auto const current_tier{static_cast<NavigationRiskTier>(risk_tiers[fighter_index].value())};
        auto const elapsed_since_scan{
            static_cast<float>(config_.navigation_tick_periods[current_tier]) *
            inputs.clock.tick_period()};
        auto const memory_retention{
            config_.settings.steering_memory_duration > 0.f
                ? static_cast<float>(std::clamp(1.0 - elapsed_since_scan /
                                                          config_.settings.steering_memory_duration,
                                                0.0,
                                                1.0))
                : 0.f};
        constexpr float minimum_dense_separation_strength{1.e-8f};
        auto const dense_traffic{
            std::cmp_greater_equal(n_nearby,
                                   config_.settings.dense_traffic_neighbour_threshold.get()) &&
            config_.settings.separation_strength > minimum_dense_separation_strength};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-construction"
#endif
        auto const observation{fighters::observe_separation(
            fighter_location,
            entity_ids[fighter_index],
            goal_direction,
            previous_memory,
            // Each scan produces its own neighbour set.
            {neighbours.data(), static_cast<std::size_t>(n_nearby)},
            dense_traffic,
            {
                .separation_radius = separation_radius,
                .immediate_distance_squared = immediate_distance_sq,
                .close_distance_squared = close_distance_sq,
                .memory_retention = static_cast<float>(memory_retention),
                .separation_strength = config_.settings.separation_strength,
                .integral_bias = integral_biases[fighter_index],
                .float_bias = float_biases[fighter_index],
            })};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        if (dense_traffic) {
            ++scratch.counters.dense_direction_selection_count;
        }
        separation_steering.set(fighter_index, observation.steering_memory);
        scratch.observed_risk_tiers[fighter_index] =
            static_cast<std::uint8_t>(observation.risk_tier);
    }
}
void Sim::apply_separation_steering() {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::apply_separation_steering");

    auto const move_distances{entities_.move_distances()};
    auto const movement_directions{sim::movement_directions(entities_)};
    auto const separation_steering{sim::separation_steering(entities_)};

    auto const fighter_count{entities_.size()};
    for (std::uint32_t index{}; index < fighter_count; ++index) {
        if (move_distances[index] <= 0.f) {
            continue;
        }

        auto const direction{
            make_separation_steering_direction(movement_directions[index],
                                               separation_steering[index],
                                               config_.settings.separation_strength)};
        if (direction) {
            movement_directions.set(index, *direction);
        }
    }
}
void Sim::scan_preferred_navigation(NavigationScratch& scratch,
                                    float const clearance,
                                    float const scan_distance,
                                    ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::scan_preferred_navigation");

    auto const count{scratch.ready_fighter_indices.num()};
    auto const starts{scratch.line_of_sight_starts.prepare(count)};
    auto const ends{scratch.line_of_sight_ends.prepare(count)};
    scratch.trace_fighter_indices.reserve(count);
    scratch.blocked_fighter_indices.reserve(count);

    auto const movement_directions{sim::movement_directions(entities_)};
    auto const move_distances{entities_.move_distances()};
    auto const locations{inputs.locations};

    for (auto const index : scratch.ready_fighter_indices) {
        auto const element{static_cast<std::size_t>(index)};
        auto const direction{movement_directions[index]};
        auto const move_distance{move_distances[element]};
        if (native_math::is_nearly_zero(direction.x(), direction.y(), direction.z(), 1.e-4f) ||
            move_distance <= 0.f) {
            continue;
        }

        auto const distance{std::min(move_distance, scan_distance)};
        auto const start{locations[index]};
        auto const trace_index{scratch.trace_fighter_indices.num()};
        starts.set(trace_index, start);
        ends.set(trace_index, start + direction * distance);
        scratch.trace_fighter_indices.add(index);
    }

    auto const clear_scan_counts{entities_.avoidance_clear_scan_counts()};
    auto const choices{entities_.avoidance_choice_indices()};

    auto const n_direct_traces{scratch.trace_fighter_indices.num()};
    if (n_direct_traces > 0) {
        execute_navigation_sweeps(scratch, n_direct_traces, clearance, inputs);
        auto const hit_entities{scratch.trace_hits.entities.view()};

        for (std::uint32_t index{}; index < n_direct_traces; ++index) {
            auto const fighter_index{scratch.trace_fighter_indices[index]};
            auto const element{static_cast<std::size_t>(fighter_index)};
            if (scratch.line_of_sight_results[index].value() == 0 ||
                hit_entities[index].is_valid()) {
                scratch.blocked_fighter_indices.add(fighter_index);
                clear_scan_counts[element] = NavigationScanCount{};
                continue;
            }
            if (choices[element].value() == AvoidanceChoice::direct_movement) {
                clear_scan_counts[element] = NavigationScanCount{};
                continue;
            }

            auto& clear_count{clear_scan_counts[element]};
            clear_count.set_value(
                static_cast<NavigationScanCount::value_type>(clear_count.value() + 1));
            if (clear_count.value() >= clear_scans_to_end_avoidance_) {
                choices[element] = AvoidanceChoice{AvoidanceChoice::direct_movement};
                clear_count = NavigationScanCount{};
            }
        }
    }
}
void Sim::scan_alternative_navigation(NavigationScratch& scratch,
                                      float const clearance,
                                      float const scan_distance,
                                      ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::scan_alternative_navigation");

    scratch.trace_fighter_indices.clear();
    scratch.trace_choice_indices.clear();
    scratch.line_of_sight_results.clear();

    auto const count{scratch.blocked_fighter_indices.num() * n_avoidance_choices_};
    auto const starts{scratch.line_of_sight_starts.prepare(count)};
    auto const ends{scratch.line_of_sight_ends.prepare(count)};
    scratch.trace_choice_indices.reserve(count);

    auto const& data{entities_};
    auto const move_distances{data.move_distances()};
    auto const locations{inputs.locations};
    auto const movement_directions{sim::movement_directions(data)};
    auto const float_biases{data.float_biases()};
    auto const integral_biases{data.integral_biases()};
    auto const choices{data.avoidance_choice_indices()};

    for (auto const index : scratch.blocked_fighter_indices) {
        auto const element{static_cast<std::size_t>(index)};
        auto const lookahead_distance{std::min(move_distances[element], scan_distance)};
        auto const start{locations[index]};
        auto const frame{make_avoidance_frame(movement_directions[index], float_biases[element])};
        std::array<Vector3f, n_avoidance_choices_> directions;
        make_avoidance_directions(frame, directions);
        std::array<std::int8_t, n_avoidance_choices_> order;
        make_avoidance_choice_order(integral_biases[element], choices[element].value(), order);

        for (auto const choice : order) {
            auto const direction{directions[static_cast<std::size_t>(choice)]};
            auto const trace_index{scratch.trace_choice_indices.num()};
            starts.set(trace_index, start);
            ends.set(trace_index, start + direction * lookahead_distance);
            scratch.trace_choice_indices.add(choice);
        }
    }

    execute_navigation_sweeps(scratch, count, clearance, inputs);
}
void Sim::execute_navigation_sweeps(NavigationScratch& scratch,
                                    std::uint32_t const trace_count,
                                    float const clearance,
                                    ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::execute_navigation_sweeps");

    if (trace_count == 0) {
        return;
    }

    auto const starts{scratch.line_of_sight_starts.view(trace_count)};
    auto const ends{scratch.line_of_sight_ends.view(trace_count)};
    scratch.line_of_sight_results.set_num(trace_count);
    inputs.spatial_query_manager.are_spheres_in_bounds(
        ends, clearance, scratch.line_of_sight_results.view());

    auto const hit_locations{scratch.trace_hits.prepare(trace_count)};
    auto const moving_half_extent{Vector3f{clearance, clearance, clearance}};
    // Fighters contribute soft steering; solid entities (including the parent capital) block.
    inputs.spatial_query_manager.sweep_closest_aabbs(
        starts, ends, moving_half_extent, hit_locations, scratch.trace_hits.entities.view());
    scratch.counters.hard_trace_count += trace_count;
}
void Sim::select_navigation_alternatives(NavigationScratch& scratch,
                                         float const safe_progress_distance,
                                         Vec3fView<true> locations) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::select_navigation_alternatives");

    auto const n_blocked_fighters{scratch.blocked_fighter_indices.num()};
    auto const choices{entities_.avoidance_choice_indices()};
    auto const hit_locations{scratch.trace_hits.locations.view(scratch.trace_hits.entities.num())};
    auto const hit_entities{scratch.trace_hits.entities.view()};

    for (std::uint32_t blocked_index{}; blocked_index < n_blocked_fighters; ++blocked_index) {
        auto const fighter_index{scratch.blocked_fighter_indices[blocked_index]};
        auto const fighter_location{locations[fighter_index]};

        auto const candidate_begin{blocked_index * n_avoidance_choices_};

        auto const candidate_count{static_cast<std::size_t>(n_avoidance_choices_)};
        // Each fighter owns a distinct candidate subrange.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#pragma clang diagnostic ignored "-Wioj-loop-view-construction"
#endif
        auto const chosen_choice{fighters::choose_navigation_alternative(
            fighter_location,
            safe_progress_distance,
            {scratch.trace_choice_indices.data() + candidate_begin, candidate_count},
            {scratch.line_of_sight_results.data() + candidate_begin, candidate_count},
            hit_locations.slice(candidate_begin, n_avoidance_choices_),
            hit_entities.subspan(candidate_begin, n_avoidance_choices_),
            AvoidanceChoice::stop_movement)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

        choices[fighter_index] = AvoidanceChoice{chosen_choice};
    }
}
void Sim::apply_navigation_choices(NavigationScratch& scratch) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::apply_navigation_choices");

    auto const choices{entities_.avoidance_choice_indices()};
    auto const risk_tiers{entities_.navigation_risk_tiers()};
    auto const lower_risk_scan_counts{entities_.navigation_lower_risk_scan_counts()};
    auto const countdown_periods{entities_.navigation_update_countdowns_periods()};
    auto const remaining_ticks{entities_.navigation_update_countdowns_remaining_ticks()};

    for (auto const index : scratch.ready_fighter_indices) {
        auto const element{static_cast<std::size_t>(index)};
        auto observed{static_cast<NavigationRiskTier>(scratch.observed_risk_tiers[index])};
        if (choices[element].value() != AvoidanceChoice::direct_movement) {
            observed = std::max(observed, NavigationRiskTier::Active);
        }
        auto const update{
            update_navigation_risk(static_cast<NavigationRiskTier>(risk_tiers[element].value()),
                                   observed,
                                   lower_risk_scan_counts[element].value(),
                                   lower_risk_scans_to_demote_)};
        risk_tiers[element] =
            NavigationRiskCode{static_cast<NavigationRiskCode::value_type>(update.tier)};
        lower_risk_scan_counts[element] = NavigationScanCount{update.lower_risk_scan_count};
        auto const period{config_.navigation_tick_periods[update.tier]};
        countdown_periods[element] = period;
        remaining_ticks[element] = period;
    }

    auto const separation_steering{sim::separation_steering(entities_)};
    auto const movement_directions{sim::movement_directions(entities_)};
    auto const float_biases{entities_.float_biases()};

    auto const move_distances{entities_.move_distances()};
    auto const fighter_count{entities_.size()};
    for (std::uint32_t index{}; index < fighter_count; ++index) {
        if (move_distances[index] <= 0.f) {
            continue;
        }

        auto const element{static_cast<std::size_t>(index)};
        auto const steering{separation_steering[index]};
        if (!native_math::is_nearly_zero(steering.x(), steering.y(), steering.z(), 1.e-4f)) {
            ++scratch.counters.separating_fighter_count;
        }
        auto const choice{choices[element].value()};
        if (is_avoidance_direction_choice(choice)) {
            auto const frame{
                make_avoidance_frame(movement_directions[index], float_biases[element])};
            movement_directions.set(index, make_avoidance_direction(frame, choice));
            ++scratch.counters.avoiding_fighter_count;
        } else if (choice == AvoidanceChoice::stop_movement) {
            movement_directions.set(index, Vector3f{0.f, 0.f, 0.f});
            ++scratch.counters.avoiding_fighter_count;
        }

        switch (static_cast<NavigationRiskTier>(risk_tiers[element].value())) {
            case NavigationRiskTier::Clear:
                ++scratch.counters.clear_risk_count;
                break;
            case NavigationRiskTier::Nearby:
                ++scratch.counters.nearby_risk_count;
                break;
            case NavigationRiskTier::Active:
                ++scratch.counters.active_risk_count;
                break;
            case NavigationRiskTier::Immediate:
                ++scratch.counters.immediate_risk_count;
                break;
            default:
                assert(false);
                break;
        }
    }
}

/* **************************************** */
// Accessors
/* **************************************** */
auto Sim::num_instances() const noexcept -> std::uint32_t {
    return entities_.size();
}

/* **************************************** */
// Targets
/* **************************************** */
void Sim::refresh_target_data(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::refresh_target_data");
    auto* const scratch_resource{&inputs.scratch_resource};

    auto const count{entities_.size()};
    auto const target_ids{entities_.target_ids()};
    auto const target_radii{entities_.target_radii()};
    FrameArray<std::uint8_t> targets{scratch_resource};
    targets.set_num(count);
    EntityQueryScratch query{scratch_resource};
    gather_motion(inputs.entity_tables,
                  query.prepare({target_ids, count}),
                  sim::target_locations(entities_),
                  sim::target_velocities(entities_),
                  targets);
    for (std::uint32_t index{}; index < count; ++index) {
        if (!targets[index]) {
            target_ids[index] = {};
        }
        auto const id{target_ids[index]};
        target_radii[index] =
            id.is_valid() ? inputs.spatial_query_manager.entity_type_radius(id.entity_type()) : 0.f;
    }
}

/* **************************************** */
// Destruction
/* **************************************** */
void Sim::remove_dead_entities(ResolutionCommitInputs inputs) {
    auto const& removals{inputs.removals};
    SANDBOX_PROFILE_SCOPE("fighters::Sim::remove_dead_entities");
    auto const launched{entities_.carrier_launched()};
    auto const teams{inputs.entity_tables.teams().values(EntityType::Fighter)};
    for (auto const id : removals) {
        live_carrier_fighters_[teams[id.index()]] -= launched[local_rows_[id]];
    }
    inputs.entity_tables.remove(removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.size() - 1])};
        entities_.unchecked_remove_at_swap(row);
    }
}

/* **************************************** */
// Combat
/* **************************************** */
void Sim::handle_firing(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("fighters::Sim::handle_firing");

    auto const locations{inputs.locations};
    auto const movement_directions{sim::movement_directions(entities_)};
    auto const move_distances{entities_.move_distances()};

    auto predicted_location =
        [locations, movement_directions, move_distances](std::uint32_t const index) {
            return locations[index] + movement_directions[index] * move_distances[index];
        };

    auto const n_ships{entities_.size()};
    auto const aim_threshold{config_.settings.fire_dot_product_threshold};
    auto const laser_max_distance{config_.settings.laser.max_distance};
    auto const laser_max_distance_sq{laser_max_distance * laser_max_distance};
    FrameArray<std::uint32_t> can_fire{&inputs.scratch_resource};

    auto const los_check_buffer{config_.settings.los_check_buffer};
    auto const attack_cooldowns{std::span{entities_.attack_cooldowns(), n_ships}};
    TickCountdownView<std::int16_t> const cooldowns{attack_cooldowns,
                                                    config_.attack_retry_cooldown_ticks};
    auto const rotations{inputs.entity_tables.orientations(EntityType::Fighter)};
    auto const entity_ids{entities_.entity_ids()};
    auto const rows{inputs.entity_tables.rows(EntityType::Fighter)};
    auto const aim{[=](auto index) {
        auto const row{rows[entity_ids[index].index()]};
        auto const rotation{rotations[row]};
        return rotate_vector(rotation, Vector3f{1.f, 0.f, 0.f});
    }};
    auto const desired{sim::desired_aiming_directions(entities_)};
    auto const target_distance_sq{entities_.target_distance_sq()};
    auto const target_ids{entities_.target_ids()};

    can_fire.reserve(n_ships);
    for (std::uint32_t index{}; index < n_ships; ++index) {
        auto const element{static_cast<std::size_t>(index)};
        if (!cooldowns.is_ready(element)) {
            continue;
        }
        if (target_distance_sq[element] > laser_max_distance_sq ||
            !target_ids[element].is_valid() || dot(aim(index), desired[index]) < aim_threshold) {
            cooldowns.restart_counter(element);
            continue;
        }

        can_fire.add(index);
    }

    auto const firing_count{can_fire.num()};
    if (firing_count == 0) {
        return;
    }

    TracePositions line_of_sight_starts{&inputs.scratch_resource};
    TracePositions line_of_sight_ends{&inputs.scratch_resource};
    auto const starts{line_of_sight_starts.prepare(firing_count)};
    auto const ends{line_of_sight_ends.prepare(firing_count)};
    auto const target_radii{entities_.target_radii()};
    auto const target_locations{sim::target_locations(entities_)};
    for (std::uint32_t index{}; index < firing_count; ++index) {
        auto const fighter_index{can_fire[index]};
        auto const element{static_cast<std::size_t>(fighter_index)};
        auto const direction{aim(fighter_index)};
        auto const end_offset{los_check_buffer + target_radii[element]};
        starts.set(index,
                   predicted_location(fighter_index) + direction * config_.fire_point_distance);
        ends.set(index, target_locations[fighter_index] - direction * end_offset);
    }

    TraceHitScratch trace_hits{&inputs.scratch_resource};
    auto const hit_locations{trace_hits.prepare(firing_count)};
    auto const hit_entities{trace_hits.entities.view()};
    inputs.spatial_query_manager.trace_closest_lines(nullptr,
                                                     line_of_sight_starts.view(firing_count),
                                                     line_of_sight_ends.view(firing_count),
                                                     hit_locations,
                                                     hit_entities);

    for (auto remaining{firing_count}; remaining > 0; --remaining) {
        auto const index{remaining - 1};
        if (hit_entities[index].is_valid()) {
            cooldowns.restart_counter(can_fire[index]);
            can_fire.remove_at_swap(index);
        }
    }

    auto const n_can_fire{can_fire.num()};
    auto& pending_fire_ids{inputs.pending_fire_ids};
    pending_fire_ids.reserve(n_can_fire);
    for (std::uint32_t i{0}; i < n_can_fire; ++i) {
        auto const ship_index{can_fire[i]};
        pending_fire_ids.add(entity_ids[ship_index]);
        attack_cooldowns[ship_index] = config_.fire_cooldown_ticks;
    }
}

} // namespace fighters
