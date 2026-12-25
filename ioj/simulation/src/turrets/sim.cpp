#include "ioj/sim/turrets/sim.h"

#include <ioj/column_math.h>
#include <ioj/countdown.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/loop_bounds.h>
#include <ioj/parallel_for.h>
#include <ioj/periodic_tick_countdown.h>
#include <ioj/projectile_intercept.h>
#include <ioj/require.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_query_scratch.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/turrets/turret_sim_config.h>
#include <ioj/tick_countdown.h>
#include <ioj/vector_math.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace ioj::sim::turrets {
/* **************************************** */
// Configuration
/* **************************************** */
// Level initialisation
void Sim::initialise(TurretSimConfig const& new_config,
                     Vector3f fire_point_offset,
                     SimClock const& clock) {
    config_ = new_config;
    fire_point_offset_ = fire_point_offset;

    SANDBOX_PROFILE_SCOPE("turrets::Sim::initialise");
    profiling::plot("Sandbox/TurretCount", 0);

    cooldown_restart_ticks_ =
        clock.duration_to_tick_period<std::int16_t>(Duration::make(config_.laser.fire_cooldown));
    cooldown_cleaner_ = 0;
}

/* **************************************** */
// Spawning
/* **************************************** */
auto Sim::register_turrets(LevelTurretSpawnEvents::View<true> const requested,
                           SpawnContext const context,
                           EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::register_turrets");
    assert(is_preparation_mutation_allowed(context.clock));
    auto const available{context.tables.available(EntityType::Turret, context.ledger)};
    auto const n_to_add{std::min(requested.size(), available)};
    auto const spawn_data{requested.slice(0, n_to_add)};
    if (n_to_add == 0) {
        return {};
    }

    std::int16_t const target_refresh_tick_period{
        context.clock.frequency_to_tick_period<std::int16_t>(
            Frequency::make(config_.target_refresh_frequency))};

    auto const first_new_index{entities_.size()};
    entities_.reserve(first_new_index + n_to_add);
    auto const entities{entities_.unchecked_add_defaulted(n_to_add)};
    auto const entities_fire_point_locations{entities.fire_point_locations()};
    auto const entities_laser_damages{entities.laser_damages()};
    auto const entities_target_refresh_countdowns_periods{
        entities.target_refresh_countdowns_periods()};
    auto const entities_target_refresh_countdowns_remaining_ticks{
        entities.target_refresh_countdowns_remaining_ticks()};
    auto const new_entity_ids{entities.entity_ids()};

    auto const spawn_data_locations{spawn_data.locations()};
    auto const spawn_data_teams{spawn_data.teams()};
    auto const spawn_data_laser_damages{spawn_data.laser_damages()};
    auto const spawn_data_rotations{spawn_data.rotations()};

    for (std::uint32_t index{}; index < n_to_add; ++index) {
        auto const location{vector_at(spawn_data_locations, index)};
        set_vector(entities_fire_point_locations, index, location + fire_point_offset_);
        entities_laser_damages[index] = spawn_data_laser_damages[index];
        entities_target_refresh_countdowns_periods[index] = target_refresh_tick_period;
        entities_target_refresh_countdowns_remaining_ticks[index] =
            static_cast<std::int16_t>(target_refresh_next_offset_);
        ++target_refresh_next_offset_;
        if (target_refresh_next_offset_ == target_refresh_tick_period) {
            target_refresh_next_offset_ = 0;
        }
    }

    context.ledger.record_spawns(
        context.tables.teams(), EntityType::Turret, spawn_data_teams, new_entity_ids);
    context.tables.append(EntityType::Turret, new_entity_ids.front().index(), spawn_data.healths());
    local_rows_.append(new_entity_ids, first_new_index);

    auto const fixed{
        context.tables.orientations(EntityType::Turret).slice(first_new_index, n_to_add)};
    auto const stationary{
        context.tables.locations(EntityType::Turret).slice(first_new_index, n_to_add)};
    make_deterministic_biases(new_entity_ids, entities.integral_biases());
    auto const spawn_data_rotations_xs{spawn_data_rotations.xs()};
    auto const spawn_data_rotations_ys{spawn_data_rotations.ys()};
    auto const spawn_data_rotations_zs{spawn_data_rotations.zs()};
    auto const spawn_data_rotations_ws{spawn_data_rotations.ws()};
    auto const fixed_xs{fixed.xs()};
    auto const fixed_ys{fixed.ys()};
    auto const fixed_zs{fixed.zs()};
    auto const fixed_ws{fixed.ws()};

    require(n_to_add <= changes.max_size() - changes.size(), "Spawn event storage exhausted");
    changes.reserve(changes.size() + n_to_add);
    auto const batch{changes.unchecked_add_uninitialised(n_to_add)};
    auto const kinds{batch.kinds()};
    auto const change_locations{batch.locations()};
    auto const change_rotations{batch.rotations()};
    auto const teams{batch.teams()};
    auto const ids{batch.ids()};

    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const location{vector_at(spawn_data_locations, i)};
        auto const rotation{Quaternion4f{spawn_data_rotations_xs[i],
                                         spawn_data_rotations_ys[i],
                                         spawn_data_rotations_zs[i],
                                         spawn_data_rotations_ws[i]}};
        set_vector(stationary, i, location);
        fixed_xs[i] = rotation.x();
        fixed_ys[i] = rotation.y();
        fixed_zs[i] = rotation.z();
        fixed_ws[i] = rotation.w();
        kinds[i] = EntityFrameChangeKind::Spawn;
        change_locations[i] = location;
        change_rotations[i] = rotation;
        teams[i] = spawn_data_teams[i];
        ids[i] = new_entity_ids[i];
    }
    return new_entity_ids;
}

/* **************************************** */
// Death handling
/* **************************************** */
void Sim::handle_dead_entities(ResolutionCommitInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::handle_dead_entities");
    if (inputs.removals.empty()) {
        return;
    }

    auto& changes{inputs.changes};
    require(inputs.removals.size() <= changes.max_size() - changes.size(),
            "Removal event storage exhausted");
    auto const count{static_cast<std::uint32_t>(inputs.removals.size())};
    changes.reserve(changes.size() + count);
    auto const batch{changes.unchecked_add_defaulted(count)};
    std::ranges::fill(batch.kinds(), EntityFrameChangeKind::Remove);
    std::ranges::copy(inputs.removals, batch.ids().begin());

    inputs.tables.remove(inputs.removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : inputs.removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.size() - 1])};
        entities_.unchecked_remove_at_swap(row);
    }
}

/* **************************************** */
// Sim phases
/* **************************************** */
// Preparation
void Sim::prepare_tick() {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::prepare_tick");

    auto const entities{entities_.view()};
    tick_countdowns<std::int16_t>(entities.laser_cooldowns(), cooldown_cleaner_, 16384);
    tick_periodic_countdowns<std::int16_t>(entities.target_refresh_countdowns_remaining_ticks());
}

// Thinking
void Sim::think(ThinkingInputs const inputs) {
    assert(is_lookup_allowed(inputs.clock));

    SANDBOX_PROFILE_SCOPE("turrets::Sim::think");
    perform_search(inputs);
    refresh_target_data(inputs);
}
void Sim::refresh_target_data(ThinkingInputs const inputs) {
    auto* const scratch_resource{&inputs.scratch_resource};

    auto const entities{entities_.view()};
    auto const count{entities.size()};
    auto const target_ids{entities.target_ids()};
    FrameArray<std::uint8_t> targets{scratch_resource};
    targets.set_num(count);
    EntityQueryScratch query{scratch_resource};
    gather_motion(inputs.tables,
                  query.prepare(target_ids),
                  entities.target_locations(),
                  entities.target_velocities(),
                  targets);
    for (std::uint32_t row{}; row < count; ++row) {
        if (!targets[row]) {
            target_ids[row] = {};
        }
    }
}
void Sim::generate_fire_commands(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::generate_fire_commands");

    fire_at_enemies(inputs);
}

// ResolutionCommit
void Sim::remove_entities(ResolutionCommitInputs const inputs) {
    assert(is_removal_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("turrets::Sim::remove_entities");

    handle_dead_entities(inputs);
}
void Sim::finish_action() {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::finish_action");
    profiling::plot("Sandbox/TurretCount", num_instances());
}

/* **************************************** */
// Accessors
/* **************************************** */
auto Sim::num_instances() const noexcept -> std::uint32_t {
    return entities_.size();
}

/* **************************************** */
// Searching
/* **************************************** */
void Sim::perform_search(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::perform_search");

    auto const n_turrets{num_instances()};
    if (n_turrets == 0) {
        return;
    }

    auto const radius{config_.detection_radius};

    parallel_for(n_turrets,
                 [this, radius, inputs](std::uint32_t const begin, std::uint32_t const end) {
                     perform_search_on_slice(begin, end, radius, inputs);
                 });
}
void Sim::perform_search_on_slice(std::uint32_t const begin,
                                  std::uint32_t const end,
                                  float const radius,
                                  ThinkingInputs const inputs) {
    constexpr std::size_t max_candidates{128};
    std::array<float, max_candidates> candidate_xs;
    std::array<float, max_candidates> candidate_ys;
    std::array<float, max_candidates> candidate_zs;
    Vectors3f starts{max_candidates, 0};
    TraceHits trace_hits{max_candidates, 0};
    std::array<EntityId, max_candidates> target_storage;
    std::array<EntityId, max_candidates> sorted;
    std::array<std::uint32_t, max_candidates> order;
    auto const target_capacity{std::span{target_storage}};
    auto const entities{entities_.view()};

    PeriodicTickCountdownView<std::int16_t> const refresh_countdowns{
        entities.target_refresh_countdowns_remaining_ticks(),
        entities.target_refresh_countdowns_periods()};
    auto const current_targets{entities.target_ids()};
    auto const locations{inputs.tables.locations(EntityType::Turret)};
    auto const spatial_rows{inputs.tables.rows(EntityType::Turret)};
    auto const rows{inputs.tables.rows()};
    auto const teams{inputs.tables.teams().values(EntityType::Turret)};
    auto const ids{entities.entity_ids()};
    auto const fire_point_locations{entities.fire_point_locations()};
    auto const integral_biases{entities.integral_biases()};

    for (std::uint32_t i{begin}; i < end; ++i) {
        if (!refresh_countdowns.try_consume(i)) {
            continue;
        }

        auto& current_target{current_targets[i]};
        if (current_target.is_valid() && !contains_entity(rows, current_target)) {
            current_target = {};
        }

        if (!current_target.is_valid()) {
            auto const turret_location{vector_at(locations, spatial_rows[ids[i].index()])};
            auto const this_team{teams[ids[i].index()]};

            auto const target_count{inputs.spatial_query_manager.collect_non_team_entities_in_range(
                inputs.tables, turret_location, this_team, radius, target_capacity)};
            if (target_count == 0) {
                continue;
            }

            starts.reset();
            starts.reserve(target_count);
            auto const start_locations{starts.unchecked_add_uninitialised(target_count)};
            trace_hits.reset();
            trace_hits.reserve(target_count);
            auto const hits{trace_hits.unchecked_add_uninitialised(target_count)};

            auto const fire_point{vector_at(fire_point_locations, i)};
            for (std::uint32_t candidate{}; candidate < target_count; ++candidate) {
                set_vector(start_locations, candidate, fire_point);
            }

            // Each turret produces a differently sized candidate batch.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#pragma clang diagnostic ignored "-Wioj-loop-view-construction"
#endif
            auto const target_ids{target_capacity.first(target_count)};
            auto const hit_entities{hits.entities()};
            auto const trace_starts{std::as_const(starts).view()};
            Vectors3f::View<false> const candidate_locations{
                target_count, candidate_xs.data(), candidate_ys.data(), candidate_zs.data()};
            Vectors3f::View<true> const trace_ends{
                target_count, candidate_xs.data(), candidate_ys.data(), candidate_zs.data()};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            gather_motion(
                inputs.tables, group_entity_ids(target_ids, sorted, order), candidate_locations);

            inputs.spatial_query_manager.trace_closest_lines(
                nullptr, trace_starts, trace_ends, hits);

            auto const target_offset{static_cast<std::uint32_t>(integral_biases[i] % target_count)};
            auto const loop_bounds{make_rotated_loop_bounds(0, target_count, target_offset)};
            for (auto const bounds : loop_bounds) {
                for (auto index{bounds.begin}; index < bounds.end; ++index) {
                    auto const candidate{target_ids[index]};
                    auto const hit_entity{hit_entities[index]};
                    if (!hit_entity.is_valid() || hit_entity == candidate) {
                        current_target = candidate;
                        break;
                    }
                }
                if (current_target.is_valid()) {
                    break;
                }
            }
        }
    }
}

/* **************************************** */
// Attacking
/* **************************************** */
void Sim::fire_at_enemies(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::fire_at_enemies");

    auto const count{num_instances()};
    FrameArray<std::uint32_t> candidate_indices{&inputs.scratch_resource};
    Vectors3f starts{count, 0};
    Vectors3f ends{count, 0};
    candidate_indices.reserve(count);
    starts.reserve(count);
    ends.reserve(count);

    auto const entities{entities_.view()};
    auto const disengage_radius{this->disengage_radius()};
    auto const disengage_radius_squared{disengage_radius * disengage_radius};
    auto cooldowns{
        TickCountdownView<std::int16_t>{entities.laser_cooldowns(), cooldown_restart_ticks_}};
    auto const target_ids{entities.target_ids()};
    auto const locations{inputs.tables.locations(EntityType::Turret)};
    auto const spatial_rows{inputs.tables.rows(EntityType::Turret)};
    auto const teams{inputs.tables.teams().values(EntityType::Turret)};
    auto const ids{entities.entity_ids()};
    auto const target_locations{entities.target_locations()};
    auto const fire_point_locations{entities.fire_point_locations()};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const element{static_cast<std::size_t>(index)};
        auto& target{target_ids[element]};
        if (!target.is_valid()) {
            continue;
        }
        if (!cooldowns.is_ready(element)) {
            continue;
        }
        if (size_squared(vector_at(locations, spatial_rows[ids[index].index()]) -
                         vector_at(target_locations, index)) >= disengage_radius_squared) {
            target = {};
            continue;
        }

        candidate_indices.add(index);
        set_vector(starts.unchecked_add_uninitialised(), 0, vector_at(fire_point_locations, index));
        set_vector(ends.unchecked_add_uninitialised(), 0, vector_at(target_locations, index));
        cooldowns.restart_counter(element);
    }

    auto const candidate_count{candidate_indices.num()};
    if (candidate_count == 0) {
        return;
    }

    TraceHits trace_hits{candidate_count, 0};
    trace_hits.reserve(candidate_count);
    auto const hits{trace_hits.unchecked_add_uninitialised(candidate_count)};
    inputs.spatial_query_manager.trace_closest_lines(
        nullptr, std::as_const(starts).view(), std::as_const(ends).view(), hits);

    auto const hit_ids{hits.entities()};
    std::uint32_t accepted_count{};
    for (std::uint32_t candidate{}; candidate < candidate_count; ++candidate) {
        auto const index{candidate_indices[candidate]};
        if (hit_ids[candidate] == target_ids[index]) {
            candidate_indices[accepted_count++] = index;
        }
    }

    auto const new_lasers{inputs.laser_simulation.append_spawn_requests(accepted_count)};
    auto const laser_locations{new_lasers.locations()};
    auto const laser_rotations{new_lasers.rotations()};
    auto const laser_rotations_xs{laser_rotations.xs()};
    auto const laser_rotations_ys{laser_rotations.ys()};
    auto const laser_rotations_zs{laser_rotations.zs()};
    auto const laser_rotations_ws{laser_rotations.ws()};
    auto const laser_velocities{new_lasers.base_velocities()};
    auto const damages{new_lasers.damages()};
    auto const laser_ids{new_lasers.instigator_ids()};
    auto const laser_sources{new_lasers.sources()};
    std::ranges::fill(new_lasers.speeds(), config_.laser.projectile_speed);
    std::ranges::fill(new_lasers.max_distances(), config_.laser.max_distance);

    auto const target_velocities{entities.target_velocities()};
    auto const laser_damages{entities.laser_damages()};

    for (std::uint32_t candidate{}; candidate < accepted_count; ++candidate) {
        auto const index{candidate_indices[candidate]};
        auto const element{static_cast<std::size_t>(index)};

        auto const location{vector_at(fire_point_locations, index)};
        auto const target_location{vector_at(target_locations, index)};
        auto const target_velocity{vector_at(target_velocities, index)};
        auto const intercept_time{solve_intercept_time(
            location, target_location, target_velocity, config_.laser.projectile_speed)};
        auto const direction{
            safe_normal(target_location + target_velocity * intercept_time - location, 1.e-8f)};
        auto const rotation{quaternion_from_forward(direction)};
        set_vector(laser_locations, candidate, location);
        laser_rotations_xs[candidate] = rotation.x();
        laser_rotations_ys[candidate] = rotation.y();
        laser_rotations_zs[candidate] = rotation.z();
        laser_rotations_ws[candidate] = rotation.w();
        set_vector(laser_velocities, candidate, Vector3f{0.f, 0.f, 0.f});
        damages[candidate] = laser_damages[element];
        laser_ids[candidate] = ids[element];
        laser_sources[candidate] = {teams[ids[element].index()], EntityType::Turret};
    }
}
auto Sim::disengage_radius() const -> float {
    return config_.detection_radius * 1.2f;
}

/* **************************************** */
// Checks
/* **************************************** */
} // namespace turrets
