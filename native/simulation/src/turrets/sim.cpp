#include "ioj/sim/turrets/sim.h"

#include <ioj/column_math.h>
#include <ioj/countdown.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/loop_bounds.h>
#include <ioj/parallel_for.h>
#include <ioj/periodic_tick_countdown.h>
#include <ioj/projectile_intercept.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/sim_clock.h>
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
void Sim::initialise(TurretSimConfig const& new_config, SimClock const& clock) {
    config_ = new_config;

    SANDBOX_PROFILE_SCOPE("turrets::Sim::initialise");
    profiling::plot("Sandbox/TurretCount", 0);

    cooldown_restart_ticks_ =
        clock.duration_to_tick_period<std::int16_t>(Duration::make(config_.laser.fire_cooldown));
    cooldown_cleaner_ = 0;
}

/* **************************************** */
// Spawning
/* **************************************** */
auto Sim::register_turrets(LevelTurretSpawnEvents::CompactConstView const spawn_data,
                           SpawnContext const context,
                           EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::register_turrets");
    assert(is_preparation_mutation_allowed(context.clock));
    spawn_data.validate();
    auto const n_to_add{spawn_data.num()};
    if (n_to_add == 0) {
        return {};
    }

    std::int16_t const target_refresh_tick_period{
        context.clock.frequency_to_tick_period<std::int16_t>(
            Frequency::make(config_.target_refresh_frequency))};

    auto const first_new_index{entities_.num()};
    entities_.add_defaulted(n_to_add);
    auto const entities{entities_.view()};
    auto const spawn_count{static_cast<std::size_t>(n_to_add)};
    auto const entities_locations{entities.view_locations().resolve()};
    auto const entities_fire_point_locations{entities.view_fire_point_locations().resolve()};
    auto const entities_teams{entities.teams()};
    auto const entities_laser_damages{entities.laser_damages()};
    auto const entities_target_refresh_countdowns_periods{
        entities.target_refresh_countdowns_periods()};
    auto const entities_target_refresh_countdowns_remaining_ticks{
        entities.target_refresh_countdowns_remaining_ticks()};
    auto const entities_rotations{entities.view_rotations().resolve()};
    auto const entities_entity_ids{entities.entity_ids()};

    auto const spawn_data_locations{spawn_data.view_locations().resolve()};
    auto const spawn_data_teams{spawn_data.teams()};
    auto const spawn_data_laser_damages{spawn_data.laser_damages()};
    auto const spawn_data_rotations{spawn_data.view_rotations().resolve()};
    auto const spawn_data_healths{spawn_data.healths()};

    for (std::uint32_t local_index{}; local_index < n_to_add; ++local_index) {
        auto const index{first_new_index + local_index};
        auto const location{vector_at(spawn_data_locations, local_index)};
        set_vector(entities_locations, index, location);
        set_vector(entities_fire_point_locations, index, location + config_.fire_point_offset);
        entities_teams[index] = spawn_data_teams[local_index];
        entities_laser_damages[index] = spawn_data_laser_damages[local_index];
        entities_target_refresh_countdowns_periods[index] = target_refresh_tick_period;
        entities_target_refresh_countdowns_remaining_ticks[index] =
            static_cast<std::int16_t>(target_refresh_next_offset_);
        ++target_refresh_next_offset_;
        if (target_refresh_next_offset_ == target_refresh_tick_period) {
            target_refresh_next_offset_ = 0;
        }
    }

    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const rotation{rotation_at(spawn_data_rotations, i)};
        set_rotation(entities_rotations, first_new_index + i, rotation);
    }
    auto const new_entity_ids{entities_entity_ids.subspan(first_new_index, n_to_add)};
    context.ledger.record_spawns(
        EntityType::Turret, spawn_data_teams, spawn_data_healths, new_entity_ids);
    auto& shared{context.tables.shared};
    shared.insert(new_entity_ids);
    auto const fixed{shared.fixed.values.view().view_orientations().resolve()};
    auto const stationary{shared.stationary.values.view().view_locations().resolve()};
    auto const shared_teams{shared.turret_teams.view().teams()};
    context.tables.health.initialise_entities<EntityType::Turret>(new_entity_ids,
                                                                  spawn_data_healths);
    make_deterministic_biases(std::span<EntityId const>{entities_entity_ids}.subspan(
                                  static_cast<std::size_t>(first_new_index), spawn_count),
                              std::span<std::uint32_t>{entities.integral_biases()}.subspan(
                                  static_cast<std::size_t>(first_new_index), spawn_count));
    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const index{first_new_index + i};
        auto const id{new_entity_ids[i]};
        auto const entry{shared.turret_lookup.rows[id.index()]};
        shared_teams[id.index()] = spawn_data_teams[i];
        stationary.set(entry.stationary, vector_at(entities_locations, index));
        fixed.set(entry.fixed, to_quaternion(rotation_at(entities_rotations, index)));
        changes.add(EntityFrameChangeKind::Spawn,
                    index,
                    vector_at(entities_locations, index),
                    rotation_at(entities_rotations, index),
                    entities_teams[index],
                    entities_entity_ids[index]);
    }
    return new_entity_ids;
}

/* **************************************** */
// Death handling
/* **************************************** */
void Sim::handle_dead_entities(ResolutionCommitInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::handle_dead_entities");
    if (inputs.local_indices_to_remove.empty()) {
        return;
    }

    auto const entities{entities_.const_view()};
    auto const entity_ids{entities.entity_ids()};

    for (auto const index : inputs.local_indices_to_remove) {
        inputs.changes.add(EntityFrameChangeKind::RemoveSwap,
                           index,
                           Vector3f{},
                           Rotator3f{},
                           Team{},
                           entity_ids[index]);
    }
    inputs.tables.shared.retire(entity_ids, inputs.local_indices_to_remove);
    inputs.tables.lookups.for_type(EntityType::Turret)
        .retire_rows(entity_ids, inputs.local_indices_to_remove);
    entities_.remove_at_swap(inputs.local_indices_to_remove);
}

/* **************************************** */
// Sim phases
/* **************************************** */
// Preparation
void Sim::update_entity_lookup_table(EntityTables& tables, [[maybe_unused]] SimClock const& clock) {
    assert(is_preparation_mutation_allowed(clock));

    auto const rows{entities_.const_view()};
    tables.publish<EntityType::Turret>(rows.entity_ids());
}
void Sim::prepare_tick(EntityTables& tables, SimClock const& clock) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::prepare_tick");

    auto const entities{entities_.view()};
    tick_countdowns<std::int16_t>(entities.laser_cooldowns(), cooldown_cleaner_, 16384);
    tick_periodic_countdowns<std::int16_t>(entities.target_refresh_countdowns_remaining_ticks());
    update_entity_lookup_table(tables, clock);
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
    auto const count{entities.num()};
    auto const target_ids{entities.target_ids()};
    FrameArray<EntityInstanceHandle> targets{scratch_resource};
    targets.set_num(count);
    inputs.spatial_query_manager.copy_entity_motion(inputs.tables.lookups,
                                                    target_ids,
                                                    entities.view_target_locations().resolve(),
                                                    entities.view_target_velocities().resolve(),
                                                    targets,
                                                    scratch_resource);
    for (std::uint32_t row{}; row < count; ++row) {
        if (!targets[row].is_valid()) {
            target_ids[row] = {};
        }
    }
}
void Sim::generate_fire_commands(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::generate_fire_commands");

    fire_at_enemies(inputs);
}

// Resolution
void Sim::resolve_damage_events(ResolutionInputs const inputs) {

    SANDBOX_PROFILE_SCOPE("turrets::Sim::resolve_damage_events");

    auto const entities{entities_.view()};
    auto const healths{inputs.tables.health.view<EntityType::Turret>()};
    sim::resolve_damage_events(inputs.damage_queue.events_for(EntityType::Turret),
                               inputs.tables.lookups.for_type(EntityType::Turret),
                               entities.view_locations().const_view().resolve(),
                               healths,
                               inputs.local_indices_to_remove,
                               inputs.entity_death_info);
}

// ResolutionCommit
void Sim::remove_entities(ResolutionCommitInputs const inputs) {
    assert(is_removal_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("turrets::Sim::remove_entities");
    sort_removal_indices(inputs.local_indices_to_remove);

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
    return entities_.num();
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
    auto* const scratch_resource{&inputs.scratch_resource};

    constexpr std::size_t max_candidates{128};
    std::array<float, max_candidates> candidate_xs;
    std::array<float, max_candidates> candidate_ys;
    std::array<float, max_candidates> candidate_zs;
    std::array<LineQueryResult, max_candidates> line_of_sight_storage;
    std::array<EntityId, max_candidates> target_storage;
    auto const target_capacity{std::span{target_storage}};
    auto const line_of_sight_capacity{std::span{line_of_sight_storage}};
    auto const entities{entities_.view()};

    PeriodicTickCountdownView<std::int16_t> const refresh_countdowns{
        entities.target_refresh_countdowns_remaining_ticks(),
        entities.target_refresh_countdowns_periods()};
    auto const current_targets{entities.target_ids()};
    auto const locations{entities.view_locations().resolve()};
    auto const turret_teams{entities.teams()};
    auto const fire_point_locations{entities.view_fire_point_locations().resolve()};
    auto const integral_biases{entities.integral_biases()};

    for (std::uint32_t i{begin}; i < end; ++i) {
        if (!refresh_countdowns.try_consume(i)) {
            continue;
        }

        auto& current_target{current_targets[i]};
        if (current_target.is_valid() && !inputs.tables.lookups.has_live_handle(current_target)) {
            current_target = {};
        }

        if (!current_target.is_valid()) {
            auto const turret_location{vector_at(locations, i)};
            auto const this_team{turret_teams[i]};

            auto const target_count{inputs.spatial_query_manager.collect_non_team_entities_in_range(
                inputs.tables, turret_location, this_team, radius, target_capacity)};

            // Each turret produces a differently sized candidate batch.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#pragma clang diagnostic ignored "-Wioj-loop-view-construction"
#endif
            auto const target_ids{target_capacity.first(target_count)};
            auto const has_line_of_sight{line_of_sight_capacity.first(target_count)};
            vectors3f::View const candidate_locations_view{
                std::span{candidate_xs}.first(target_count),
                std::span{candidate_ys}.first(target_count),
                std::span{candidate_zs}.first(target_count)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            inputs.spatial_query_manager.copy_entity_locations(
                inputs.tables.lookups, target_ids, candidate_locations_view, scratch_resource);

            inputs.spatial_query_manager.has_line_of_sight_to_targets(
                vector_at(fire_point_locations, i),
                candidate_locations_view.const_view(),
                target_ids,
                has_line_of_sight,
                scratch_resource);

            if (target_count > 0) {
                auto const target_offset{static_cast<std::uint32_t>(
                    integral_biases[i] % static_cast<std::uint32_t>(target_count))};
                auto const loop_bounds{make_rotated_loop_bounds(0, target_count, target_offset)};
                for (auto const bounds : loop_bounds) {
                    for (auto candidate_index{bounds.begin}; candidate_index < bounds.end;
                         ++candidate_index) {
                        auto const element{candidate_index};
                        if (has_line_of_sight[element].value() == 0) {
                            continue;
                        }

                        auto const candidate{target_ids[element]};
                        current_target = candidate;
                        break;
                    }
                    if (current_target.is_valid()) {
                        break;
                    }
                }
            }
        }
    }
}

/* **************************************** */
// Attacking
/* **************************************** */
void Sim::fire_at_enemies(ThinkingInputs const inputs) {
    auto* const scratch_resource{&inputs.scratch_resource};

    SANDBOX_PROFILE_SCOPE("turrets::Sim::fire_at_enemies");

    auto const count{num_instances()};
    FrameArray<std::uint32_t> candidate_indices{scratch_resource};
    FrameArray<EntityId> hit_ids{scratch_resource};
    Vectors3f starts{*scratch_resource};
    Vectors3f ends{*scratch_resource};
    candidate_indices.reserve(count);
    starts.reserve(count);
    ends.reserve(count);

    auto const entities{entities_.view()};
    auto const disengage_radius{this->disengage_radius()};
    auto const disengage_radius_squared{disengage_radius * disengage_radius};
    auto cooldowns{
        TickCountdownView<std::int16_t>{entities.laser_cooldowns(), cooldown_restart_ticks_}};
    auto const target_ids{entities.target_ids()};
    auto const locations{entities.view_locations().resolve()};
    auto const target_locations{entities.view_target_locations().resolve()};
    auto const fire_point_locations{entities.view_fire_point_locations().resolve()};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const element{static_cast<std::size_t>(index)};
        auto& target{target_ids[element]};
        if (!target.is_valid()) {
            continue;
        }
        if (!cooldowns.is_ready(element)) {
            continue;
        }
        if (size_squared(vector_at(locations, index) - vector_at(target_locations, index)) >=
            disengage_radius_squared) {
            target = {};
            continue;
        }

        candidate_indices.add(index);
        starts.add(vector_at(fire_point_locations, index));
        ends.add(vector_at(target_locations, index));
        cooldowns.restart_counter(element);
    }

    auto const candidate_count{candidate_indices.num()};
    if (candidate_count == 0) {
        return;
    }
    hit_ids.set_num(candidate_count);

    inputs.spatial_query_manager.trace_line_of_sight(
        starts.const_view().resolve(),
        ends.const_view().resolve(),
        {hit_ids.data(), static_cast<std::size_t>(candidate_count)},
        scratch_resource);

    std::uint32_t accepted_count{};
    for (std::uint32_t candidate{}; candidate < candidate_count; ++candidate) {
        auto const index{candidate_indices[candidate]};
        if (hit_ids[candidate] == target_ids[index]) {
            candidate_indices[accepted_count++] = index;
        }
    }

    auto const new_lasers{inputs.laser_simulation.append_spawn_requests(accepted_count)};
    auto const laser_locations{new_lasers.view_locations().resolve()};
    auto const laser_rotations{new_lasers.view_rotations().resolve()};
    auto const laser_velocities{new_lasers.view_base_velocities().resolve()};
    auto const damages{new_lasers.damages()};
    auto const laser_ids{new_lasers.instigator_ids()};
    auto const laser_sources{new_lasers.sources()};
    std::ranges::fill(new_lasers.speeds(), config_.laser.projectile_speed);
    std::ranges::fill(new_lasers.max_distances(), config_.laser.max_distance);

    auto const target_velocities{entities.view_target_velocities().resolve()};
    auto const laser_damages{entities.laser_damages()};
    auto const entity_ids{entities.entity_ids()};
    auto const teams{entities.teams()};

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
        Rotator3f rotation{};
        native_math::to_rotations(&rotation.pitch,
                                  &rotation.yaw,
                                  &rotation.roll,
                                  &direction.x(),
                                  &direction.y(),
                                  &direction.z(),
                                  1);
        set_vector(laser_locations, candidate, location);
        set_rotation(laser_rotations, candidate, rotation);
        set_vector(laser_velocities, candidate, Vector3f{0.f, 0.f, 0.f});
        damages[candidate] = laser_damages[element];
        laser_ids[candidate] = entity_ids[element];
        laser_sources[candidate] = {teams[element], EntityType::Turret};
    }
}
auto Sim::disengage_radius() const -> float {
    return config_.detection_radius * 1.2f;
}

/* **************************************** */
// Checks
/* **************************************** */
} // namespace turrets
