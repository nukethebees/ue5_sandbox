#include "ioj/sim/turrets/sim.h"

#include <ioj/countdown.h>
#include <ioj/frame_array.h>
#include <ioj/loop_bounds.h>
#include <ioj/parallel_for.h>
#include <ioj/periodic_tick_countdown.h>
#include <ioj/projectile_intercept.h>
#include <ioj/require.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_scratch.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_query_scratch.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/turrets/turret_projections.h>
#include <ioj/sim/turrets/turret_sim_config.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/tick_countdown.h>
#include <ioj/vector_math.h>
#include <ioj/vector_views.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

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
auto Sim::register_turrets(LevelTurretSpawnEvents const& spawn_data,
                           std::uint32_t const first,
                           std::uint32_t const count,
                           SpawnContext const context,
                           EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::register_turrets");
    assert(is_preparation_mutation_allowed(context.clock));
    assert(first <= spawn_data.size() && count <= spawn_data.size() - first);
    auto const available{context.tables.available(EntityType::Turret, context.ledger)};
    auto const n_to_add{std::min(count, available)};
    if (n_to_add == 0) {
        return {};
    }

    std::int16_t const target_refresh_tick_period{
        context.clock.frequency_to_tick_period<std::int16_t>(
            Frequency::make(config_.target_refresh_frequency))};

    entities_.reserve(entities_.size() + n_to_add);
    auto const first_new_index{entities_.unchecked_add_uninitialised(n_to_add)};
    auto const new_entity_ids{std::span{entities_.entity_ids(first_new_index), n_to_add}};
    std::fill_n(entities_.target_ids(first_new_index), n_to_add, EntityId{});
    std::fill_n(entities_.laser_cooldowns(first_new_index), n_to_add, std::int16_t{});

    auto const fire_points{fire_point_locations(entities_).slice(first_new_index, n_to_add)};
    auto const damages{entities_.laser_damages(first_new_index)};
    auto const periods{entities_.target_refresh_countdowns_periods(first_new_index)};
    auto const remaining_ticks{
        entities_.target_refresh_countdowns_remaining_ticks(first_new_index)};

    auto const spawn_data_locations{sim::locations(spawn_data).slice(first, n_to_add)};
    auto const spawn_data_teams{std::span{spawn_data.teams(first), n_to_add}};
    auto const spawn_data_laser_damages{spawn_data.laser_damages(first)};
    auto const spawn_data_rotations{sim::rotations(spawn_data).slice(first, n_to_add)};

    for (std::uint32_t index{}; index < n_to_add; ++index) {
        auto const location{spawn_data_locations[index]};
        fire_points.set(index, location + fire_point_offset_);
        damages[index] = spawn_data_laser_damages[index];
        periods[index] = target_refresh_tick_period;
        remaining_ticks[index] = static_cast<std::int16_t>(target_refresh_next_offset_);
        ++target_refresh_next_offset_;
        if (target_refresh_next_offset_ == target_refresh_tick_period) {
            target_refresh_next_offset_ = 0;
        }
    }

    context.ledger.record_spawns(
        context.tables.teams(), EntityType::Turret, spawn_data_teams, new_entity_ids);
    context.tables.append(EntityType::Turret,
                          new_entity_ids.front().index(),
                          std::span{spawn_data.healths(first), n_to_add});
    local_rows_.append(new_entity_ids, first_new_index);

    auto const fixed{
        context.tables.orientations(EntityType::Turret).slice(first_new_index, n_to_add)};
    auto const stationary{
        context.tables.locations(EntityType::Turret).slice(first_new_index, n_to_add)};
    make_deterministic_biases(new_entity_ids,
                              {entities_.integral_biases(first_new_index), n_to_add});

    require(n_to_add <= changes.max_size() - changes.size(), "Spawn event storage exhausted");
    changes.reserve(changes.size() + n_to_add);
    auto const first_change{changes.unchecked_add_uninitialised(n_to_add)};
    auto const kinds{changes.kinds(first_change)};
    auto const change_locations{changes.locations(first_change)};
    auto const change_rotations{changes.rotations(first_change)};
    auto const teams{changes.teams(first_change)};
    auto const ids{changes.ids(first_change)};

    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const location{spawn_data_locations[i]};
        auto const rotation{spawn_data_rotations[i]};
        stationary.set(i, location);
        fixed.set(i, rotation);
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
    auto const first_change{changes.unchecked_add_uninitialised(count)};
    std::fill_n(changes.kinds(first_change), count, EntityFrameChangeKind::Remove);
    std::ranges::copy(inputs.removals, changes.ids(first_change));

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

    auto const count{entities_.size()};
    tick_countdowns<std::int16_t>({entities_.laser_cooldowns(), count}, cooldown_cleaner_, 16384);
    tick_periodic_countdowns<std::int16_t>(
        {entities_.target_refresh_countdowns_remaining_ticks(), count});
}

// Thinking
void Sim::think(ThinkingInputs const inputs) {
    assert(is_lookup_allowed(inputs.clock));

    SANDBOX_PROFILE_SCOPE("turrets::Sim::think");
    perform_search(inputs.tables, inputs.spatial_query_manager);
    refresh_target_data(inputs);
}
void Sim::refresh_target_data(ThinkingInputs const inputs) {
    auto* const scratch_resource{&inputs.scratch_resource};

    auto const count{entities_.size()};
    auto const target_ids{entities_.target_ids()};
    FrameArray<std::uint8_t> targets{scratch_resource};
    targets.set_num(count);
    EntityQueryScratch query{scratch_resource};
    gather_motion(inputs.tables,
                  query.prepare({target_ids, count}),
                  sim::target_locations(entities_),
                  sim::target_velocities(entities_),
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
void Sim::perform_search(EntityTables const& tables, SpatialQueryManager const& spatial_queries) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::perform_search");

    auto const n_turrets{num_instances()};
    if (n_turrets == 0) {
        return;
    }

    auto const radius{config_.detection_radius};

    parallel_for(n_turrets,
                 [this, radius, &tables, &spatial_queries](std::uint32_t const begin,
                                                           std::uint32_t const end) {
                     perform_search_on_slice(begin, end, radius, tables, spatial_queries);
                 });
}
void Sim::perform_search_on_slice(std::uint32_t const begin,
                                  std::uint32_t const end,
                                  float const radius,
                                  EntityTables const& tables,
                                  SpatialQueryManager const& spatial_queries) {
    constexpr std::size_t max_candidates{128};
    std::array<float, max_candidates> candidate_xs;
    std::array<float, max_candidates> candidate_ys;
    std::array<float, max_candidates> candidate_zs;
    std::array<float, max_candidates> start_xs;
    std::array<float, max_candidates> start_ys;
    std::array<float, max_candidates> start_zs;
    std::array<float, max_candidates> hit_xs;
    std::array<float, max_candidates> hit_ys;
    std::array<float, max_candidates> hit_zs;
    std::array<EntityId, max_candidates> hit_entities;
    std::array<EntityId, max_candidates> target_storage;
    std::array<EntityId, max_candidates> sorted;
    std::array<std::uint32_t, max_candidates> order;
    auto const target_capacity{std::span{target_storage}};

    auto const count{entities_.size()};
    PeriodicTickCountdownView<std::int16_t> const refresh_countdowns{
        {entities_.target_refresh_countdowns_remaining_ticks(), count},
        {entities_.target_refresh_countdowns_periods(), count}};
    auto const current_targets{entities_.target_ids()};
    auto const locations{tables.locations(EntityType::Turret)};
    auto const spatial_rows{tables.rows(EntityType::Turret)};
    auto const rows{tables.rows()};
    auto const teams{tables.teams().values(EntityType::Turret)};
    auto const ids{entities_.entity_ids()};
    auto const fire_point_locations{sim::fire_point_locations(entities_)};
    auto const integral_biases{entities_.integral_biases()};

    for (std::uint32_t i{begin}; i < end; ++i) {
        if (!refresh_countdowns.try_consume(i)) {
            continue;
        }

        auto& current_target{current_targets[i]};
        if (current_target.is_valid() && !contains_entity(rows, current_target)) {
            current_target = {};
        }

        if (!current_target.is_valid()) {
            auto const turret_location{locations[spatial_rows[ids[i].index()]]};
            auto const this_team{teams[ids[i].index()]};

            auto const target_count{spatial_queries.collect_non_team_entities_in_range(
                tables, turret_location, this_team, radius, target_capacity)};
            if (target_count == 0) {
                continue;
            }

            // Each turret produces a differently sized candidate batch.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#pragma clang diagnostic ignored "-Wioj-loop-view-construction"
#endif
            auto const target_ids{target_capacity.first(target_count)};
            Vec3fView<false> const start_locations{
                target_count, start_xs.data(), start_ys.data(), start_zs.data()};
            Vec3fView<true> const trace_starts{
                target_count, start_xs.data(), start_ys.data(), start_zs.data()};
            Vec3fView<false> const hit_locations{
                target_count, hit_xs.data(), hit_ys.data(), hit_zs.data()};
            std::span<EntityId> const hit_ids{hit_entities.data(), target_count};
            Vec3fView<false> const candidate_locations{
                target_count, candidate_xs.data(), candidate_ys.data(), candidate_zs.data()};
            Vec3fView<true> const trace_ends{
                target_count, candidate_xs.data(), candidate_ys.data(), candidate_zs.data()};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            auto const fire_point{fire_point_locations[i]};
            for (std::uint32_t candidate{}; candidate < target_count; ++candidate) {
                start_locations.set(candidate, fire_point);
            }

            gather_motion(tables, group_entity_ids(target_ids, sorted, order), candidate_locations);

            spatial_queries.trace_closest_lines(
                nullptr, trace_starts, trace_ends, hit_locations, hit_ids);

            auto const target_offset{static_cast<std::uint32_t>(integral_biases[i] % target_count)};
            auto const loop_bounds{make_rotated_loop_bounds(0, target_count, target_offset)};
            for (auto const bounds : loop_bounds) {
                for (auto index{bounds.begin}; index < bounds.end; ++index) {
                    auto const candidate{target_ids[index]};
                    auto const hit_entity{hit_ids[index]};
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
    TracePositions starts{&inputs.scratch_resource};
    TracePositions ends{&inputs.scratch_resource};
    candidate_indices.reserve(count);
    auto const start_locations{starts.prepare(count)};
    auto const end_locations{ends.prepare(count)};

    auto const disengage_radius{this->disengage_radius()};
    auto const disengage_radius_squared{disengage_radius * disengage_radius};
    auto cooldowns{TickCountdownView<std::int16_t>{{entities_.laser_cooldowns(), count},
                                                   cooldown_restart_ticks_}};
    auto const target_ids{entities_.target_ids()};
    auto const locations{inputs.tables.locations(EntityType::Turret)};
    auto const spatial_rows{inputs.tables.rows(EntityType::Turret)};
    auto const teams{inputs.tables.teams().values(EntityType::Turret)};
    auto const ids{entities_.entity_ids()};
    auto const target_locations{sim::target_locations(entities_)};
    auto const fire_point_locations{sim::fire_point_locations(entities_)};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const element{static_cast<std::size_t>(index)};
        auto& target{target_ids[element]};
        if (!target.is_valid()) {
            continue;
        }
        if (!cooldowns.is_ready(element)) {
            continue;
        }
        if (size_squared(locations[spatial_rows[ids[index].index()]] - target_locations[index]) >=
            disengage_radius_squared) {
            target = {};
            continue;
        }

        auto const candidate{candidate_indices.num()};
        start_locations.set(candidate, fire_point_locations[index]);
        end_locations.set(candidate, target_locations[index]);
        candidate_indices.add(index);
        cooldowns.restart_counter(element);
    }

    auto const candidate_count{candidate_indices.num()};
    if (candidate_count == 0) {
        return;
    }

    TraceHitScratch trace_hits{&inputs.scratch_resource};
    auto const hit_locations{trace_hits.prepare(candidate_count)};
    auto const hit_ids{trace_hits.entities.view()};
    inputs.spatial_query_manager.trace_closest_lines(
        nullptr, starts.view(candidate_count), ends.view(candidate_count), hit_locations, hit_ids);

    std::uint32_t accepted_count{};
    for (std::uint32_t candidate{}; candidate < candidate_count; ++candidate) {
        auto const index{candidate_indices[candidate]};
        if (hit_ids[candidate] == target_ids[index]) {
            candidate_indices[accepted_count++] = index;
        }
    }

    auto const [requests, first] = inputs.laser_simulation.append_spawn_requests(accepted_count);
    auto const laser_locations{sim::locations(requests).slice(first, accepted_count)};
    auto const laser_rotations{sim::rotations(requests).slice(first, accepted_count)};
    auto const laser_velocities{sim::base_velocities(requests).slice(first, accepted_count)};
    auto const damages{requests.damages(first)};
    auto const laser_ids{requests.instigator_ids(first)};
    auto const laser_sources{requests.sources(first)};
    std::fill_n(requests.speeds(first), accepted_count, config_.laser.projectile_speed);
    std::fill_n(requests.max_distances(first), accepted_count, config_.laser.max_distance);

    auto const target_velocities{sim::target_velocities(entities_)};
    auto const laser_damages{entities_.laser_damages()};

    for (std::uint32_t candidate{}; candidate < accepted_count; ++candidate) {
        auto const index{candidate_indices[candidate]};
        auto const element{static_cast<std::size_t>(index)};

        auto const location{fire_point_locations[index]};
        auto const target_location{target_locations[index]};
        auto const target_velocity{target_velocities[index]};
        auto const intercept_time{solve_intercept_time(
            location, target_location, target_velocity, config_.laser.projectile_speed)};
        auto const direction{
            safe_normal(target_location + target_velocity * intercept_time - location, 1.e-8f)};
        auto const rotation{quaternion_from_forward(direction)};
        laser_locations.set(candidate, location);
        laser_rotations.set(candidate, rotation);
        laser_velocities.set(candidate, Vector3f{0.f, 0.f, 0.f});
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
