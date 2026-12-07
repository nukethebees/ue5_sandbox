#include "ioj/sim/turrets/sim.h"

#include <ioj/column_math.h>
#include <ioj/countdown.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/loop_bounds.h>
#include <ioj/parallel_for.h>
#include <ioj/periodic_tick_countdown.h>
#include <ioj/projectile_intercept.h>
#include <ioj/quaternion.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/beams/energy_beams.h>
#include <ioj/sim/beams/sim.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/lasers/volley_schedule.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/sim/turrets/turret_sim_config.h>
#include <ioj/sim/turrets/turret_weapon.h>
#include <ioj/vector_math.h>
#include <ioj/vector_normalization.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace ioj::sim::turrets {
/* **************************************** */
// Configuration
/* **************************************** */
// Level initialisation
void Sim::initialise(TurretSimConfig const& new_config) {
    config_ = new_config;

    SANDBOX_PROFILE_SCOPE("turrets::Sim::initialise");
    profiling::plot("Sandbox/TurretCount", 0);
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
    auto const entities_fire_point_locations{entities.view_fire_point_locations().resolve()};
    auto const entities_teams{entities.teams()};
    auto const entities_laser_damages{entities.laser_damages()};
    auto const entities_target_refresh_countdowns_periods{
        entities.target_refresh_countdowns_periods()};
    auto const entities_target_refresh_countdowns_remaining_ticks{
        entities.target_refresh_countdowns_remaining_ticks()};
    auto const entities_entity_ids{entities.entity_ids()};

    auto const spawn_data_locations{spawn_data.view_locations().resolve()};
    auto const spawn_data_teams{spawn_data.teams()};
    auto const spawn_data_laser_damages{spawn_data.laser_damages()};
    auto const spawn_data_rotations{spawn_data.view_rotations().resolve()};
    auto const spawn_data_healths{spawn_data.healths()};
    auto const added{entities.view(first_new_index, n_to_add)};
    std::ranges::copy(spawn_data.weapons(), added.weapons().begin());
    std::ranges::copy(spawn_data.beam_max_distances(), added.beam_max_distances().begin());
    std::ranges::copy(spawn_data.beam_radii(), added.beam_radii().begin());
    std::ranges::copy(spawn_data.beam_damage_per_second(), added.beam_damage_per_second().begin());

    for (std::uint32_t local_index{}; local_index < n_to_add; ++local_index) {
        auto const index{first_new_index + local_index};
        auto const location{vector_at(spawn_data_locations, local_index)};
        auto const rotation{to_quaternion(rotation_at(spawn_data_rotations, local_index))};
        auto const offset{rotate_vector(rotation, config_.fire_point_offset)};
        set_vector(entities_fire_point_locations, index, location + offset);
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

    auto const new_entity_ids{entities_entity_ids.subspan(first_new_index, n_to_add)};
    context.ledger.record_spawns(
        EntityType::Turret, spawn_data_teams, spawn_data_healths, new_entity_ids);
    context.tables.health.initialise_entities<EntityType::Turret>(new_entity_ids,
                                                                  spawn_data_healths);
    make_deterministic_biases(std::span<EntityId const>{entities_entity_ids}.subspan(
                                  static_cast<std::size_t>(first_new_index), spawn_count),
                              std::span<std::uint32_t>{entities.integral_biases()}.subspan(
                                  static_cast<std::size_t>(first_new_index), spawn_count));
    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const index{first_new_index + i};
        context.tables.locations.initialise(entities_entity_ids[index],
                                            Vector3d{spawn_data_locations[i]});
        auto const rotation{rotation_at(spawn_data_rotations, i)};
        context.tables.orientations.initialise(entities_entity_ids[index],
                                               Quaternion4d{to_quaternion(rotation)});
        changes.add(EntityFrameChangeKind::Spawn,
                    index,
                    spawn_data_locations[i],
                    rotation,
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
    auto const beam_ids{entities.beam_ids()};

    for (auto const index : inputs.local_indices_to_remove) {
        if (beam_ids[index].is_valid()) {
            inputs.energy_beams.stop(beam_ids[index]);
        }
        inputs.changes.add(EntityFrameChangeKind::RemoveSwap,
                           index,
                           Vector3f{},
                           Rotator3f{},
                           Team{},
                           entity_ids[index]);
    }
    inputs.tables.lookups.for_type(EntityType::Turret)
        .retire_rows(entity_ids, inputs.local_indices_to_remove);
    entities_.remove_at_swap(inputs.local_indices_to_remove);
    inputs.tables.gather_motion(EntityType::Turret, entities_.const_view().entity_ids());
}

/* **************************************** */
// Sim phases
/* **************************************** */
// Preparation
void Sim::update_entity_lookup_table(EntityTables& tables, [[maybe_unused]] SimClock const& clock) {
    assert(is_preparation_mutation_allowed(clock));

    auto const rows{entities_.const_view()};
    tables.publish<EntityType::Turret>(rows.entity_ids(), rows.teams(), config_.max_health);
}
void Sim::prepare_tick(EntityTables& tables, SimClock const& clock) {
    SANDBOX_PROFILE_SCOPE("turrets::Sim::prepare_tick");

    auto const entities{entities_.view()};
    tick_periodic_countdowns<std::int16_t>(entities.target_refresh_countdowns_remaining_ticks());
    update_entity_lookup_table(tables, clock);
}

// Thinking
void Sim::think(ThinkingInputs const inputs) {
    assert(is_lookup_allowed(inputs.clock));

    SANDBOX_PROFILE_PHASE("turrets::Sim::think");
    perform_search(inputs);
    refresh_target_data(inputs);
}
void Sim::refresh_target_data(ThinkingInputs const inputs) {
    SANDBOX_PROFILE_PHASE("turrets::Sim::refresh_target_data");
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
    SANDBOX_PROFILE_PHASE("turrets::Sim::generate_fire_commands");

    FrameArray<std::uint32_t> projectile_rows{&inputs.scratch_resource};
    FrameArray<std::uint32_t> beam_rows{&inputs.scratch_resource};
    auto const weapons{entities_.const_view().weapons()};
    auto const ids{entities_.const_view().entity_ids()};
    auto const count{num_instances()};
    for (std::uint32_t row{}; row < count; ++row) {
        switch (weapons[row]) {
            case TurretWeapon::Projectile:
                if (inputs.economy.powered(ids[row])) {
                    projectile_rows.add(row);
                }
                break;
            case TurretWeapon::Beam:
                beam_rows.add(row);
                break;
        }
    }

    fire_projectiles(inputs, projectile_rows.view());
    submit_beams(inputs, beam_rows.view());
}

// Resolution
void Sim::resolve_damage_events(ResolutionInputs const inputs) {

    SANDBOX_PROFILE_SCOPE("turrets::Sim::resolve_damage_events");

    resolve_beam_contacts(inputs);
    auto const healths{inputs.tables.health.view<EntityType::Turret>()};
    sim::resolve_damage_events(inputs.damage,
                               EntityType::Turret,
                               config_.max_health,
                               inputs.tables.lookups.for_type(EntityType::Turret),
                               inputs.tables.locations.rows(EntityType::Turret),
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
    SANDBOX_PROFILE_PHASE("turrets::Sim::perform_search");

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
    std::array<EntityId, max_candidates> ignored_emitters;
    auto const target_capacity{std::span{target_storage}};
    auto const line_of_sight_capacity{std::span{line_of_sight_storage}};
    auto const entities{entities_.view()};

    PeriodicTickCountdownView<std::int16_t> const refresh_countdowns{
        entities.target_refresh_countdowns_remaining_ticks(),
        entities.target_refresh_countdowns_periods()};
    auto const current_targets{entities.target_ids()};
    auto const locations{inputs.tables.locations.rows(EntityType::Turret)};
    auto const turret_teams{entities.teams()};
    auto const fire_point_locations{entities.view_fire_point_locations().resolve()};
    auto const integral_biases{entities.integral_biases()};
    auto const ids{entities.entity_ids()};
    auto const weapons{entities.weapons()};
    auto const beam_ranges{entities.beam_max_distances()};
    auto const cooldowns{entities.laser_cooldowns()};
    auto const refresh_ticks{entities.target_refresh_countdowns_remaining_ticks()};

    for (std::uint32_t i{begin}; i < end; ++i) {
        if (inputs.economy.turret_power_changed(ids[i])) {
            current_targets[i] = {};
            cooldowns[i] = 0.;
            refresh_ticks[i] = 0;
        }
        if (!inputs.economy.powered(ids[i])) {
            continue;
        }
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
            auto const muzzle{vector_at(fire_point_locations, i)};
            auto const beam{weapons[i] == TurretWeapon::Beam};

            auto const target_count{inputs.spatial_query_manager.collect_non_team_entities_in_range(
                inputs.tables.lookups,
                beam ? muzzle : turret_location,
                this_team,
                beam ? beam_ranges[i] : radius,
                target_capacity,
                scratch_resource)};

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

            std::span<EntityId const> ignored;
            if (beam) {
                std::fill_n(ignored_emitters.begin(), target_count, ids[i]);
                ignored = {ignored_emitters.data(), target_count};
            }
            inputs.spatial_query_manager.has_line_of_sight_to_targets(
                muzzle,
                candidate_locations_view.const_view(),
                target_ids,
                has_line_of_sight,
                scratch_resource,
                ignored);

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
                        if (beam && !is_damageable(candidate.entity_type())) {
                            continue;
                        }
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
void Sim::fire_projectiles(ThinkingInputs const inputs, std::span<std::uint32_t const> rows) {
    auto* const scratch_resource{&inputs.scratch_resource};

    SANDBOX_PROFILE_PHASE("turrets::Sim::fire_projectiles");

    auto const count{static_cast<std::uint32_t>(rows.size())};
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
    auto const dt{inputs.clock.tick_period()};
    auto const cooldowns{entities.laser_cooldowns()};
    auto const target_ids{entities.target_ids()};
    auto const locations{inputs.tables.locations.rows(EntityType::Turret)};
    auto const target_locations{entities.view_target_locations().resolve()};
    auto const fire_point_locations{entities.view_fire_point_locations().resolve()};

    for (auto const index : rows) {
        auto const element{static_cast<std::size_t>(index)};
        auto& target{target_ids[element]};
        auto& remaining{cooldowns[element]};
        if (!target.is_valid() || remaining >= dt) {
            remaining = std::max(0.0, remaining - dt);
            continue;
        }

        if (size_squared(vector_at(locations, index) - vector_at(target_locations, index)) >=
            disengage_radius_squared) {
            target = {};
            remaining = 0.0;
            continue;
        }

        candidate_indices.add(index);
        starts.add(vector_at(fire_point_locations, index));
        ends.add(vector_at(target_locations, index));
    }

    auto const candidate_count{candidate_indices.num()};
    if (candidate_count == 0) {
        return;
    }
    hit_ids.set_num(candidate_count);

    inputs.spatial_query_manager.trace_line_of_sight(starts.const_view().resolve(),
                                                     ends.const_view().resolve(),
                                                     hit_ids.view(),
                                                     scratch_resource);

    auto const target_velocities{entities.view_target_velocities().resolve()};
    auto const laser_damages{entities.laser_damages()};
    auto const entity_ids{entities.entity_ids()};
    auto const teams{entities.teams()};

    for (std::uint32_t candidate{}; candidate < candidate_count; ++candidate) {
        auto const index{candidate_indices[candidate]};
        auto const volleys{
            schedule_volleys(cooldowns[index], dt, config_.laser.seconds_between_rounds())};
        if (hit_ids[candidate] != target_ids[index]) {
            continue;
        }

        auto const requests{inputs.laser_simulation.append_spawn_requests(volleys.count)};
        auto const laser_locations{requests.view_locations().resolve()};
        auto const laser_rotations{requests.view_rotations().resolve()};
        auto const laser_velocities{requests.view_base_velocities().resolve()};
        auto const offsets{requests.fire_offsets()};
        std::ranges::fill(requests.speeds(), config_.laser.projectile_speed);
        std::ranges::fill(requests.max_distances(), config_.laser.max_distance);
        std::ranges::fill(requests.damages(), laser_damages[index]);
        std::ranges::fill(requests.instigator_ids(), entity_ids[index]);
        std::ranges::fill(requests.sources(), LaserSource{teams[index], EntityType::Turret});

        auto const location{vector_at(fire_point_locations, index)};
        auto const target_location{vector_at(target_locations, index)};
        auto const target_velocity{vector_at(target_velocities, index)};
        for (std::uint32_t volley{}; volley < volleys.count; ++volley) {
            auto const offset{static_cast<float>(volleys.offset(volley))};
            auto const target_at_fire{target_location + target_velocity * offset};
            auto const intercept_time{solve_intercept_time(
                location, target_at_fire, target_velocity, config_.laser.projectile_speed)};
            auto const direction{native_math::safe_normal(
                target_at_fire + target_velocity * intercept_time - location, 1.e-8f)};
            offsets[volley] = offset;
            set_vector(laser_locations, volley, location);
            set_rotation(laser_rotations, volley, direction_to_rotation(direction));
            set_vector(laser_velocities, volley, Vector3f{0.f, 0.f, 0.f});
        }
    }
}
void Sim::submit_beams(ThinkingInputs const inputs, std::span<std::uint32_t const> rows) {
    SANDBOX_PROFILE_PHASE("turrets::Sim::submit_beams");
    auto const entities{entities_.view()};
    auto const targets{entities.target_ids()};
    auto const muzzles{entities.view_fire_point_locations().resolve()};
    auto const locations{entities.view_target_locations().resolve()};
    auto const ranges{entities.beam_max_distances()};
    auto const ids{entities.entity_ids()};
    auto const teams{entities.teams()};
    auto const radii{entities.beam_radii()};
    auto const damage_rates{entities.beam_damage_per_second()};
    auto const overheated{entities.beam_overheated()};
    auto const beam_ids{entities.beam_ids()};
    auto& energy{inputs.beam_simulation.energy()};

    for (auto const row : rows) {
        auto const source{ids[row]};
        if (inputs.economy.turret_power_changed(source)) {
            inputs.beam_simulation.reset_emitter(source);
        }

        auto const muzzle{vector_at(muzzles, row)};
        auto const aim{vector_at(locations, row)};
        auto const enabled{!overheated[row] && inputs.economy.powered(source)};
        if (enabled && targets[row].is_valid() &&
            size_squared(muzzle - aim) > ranges[row] * ranges[row]) {
            targets[row] = {};
        }

        auto const firing{enabled && targets[row].is_valid()};
        auto& id{beam_ids[row]};
        if (id.is_valid() && (!firing || energy.target(id) != targets[row])) {
            energy.stop(id);
            id = {};
        }
        if (!firing) {
            continue;
        }

        if (!id.is_valid()) {
            id = energy.start(beams::BeamStyle::Attack,
                              source,
                              {muzzle, aim, teams[row], radii[row]},
                              targets[row],
                              damage_rates[row]);
        } else {
            energy.update_endpoints(id, muzzle, aim);
        }
    }
}
void Sim::resolve_beam_contacts(ResolutionInputs const inputs) {
    auto const count{num_instances()};
    FrameArray<std::uint8_t> in_contact{&inputs.scratch};
    in_contact.set_num(count);
    auto const handles{inputs.tables.lookups.for_type(EntityType::Turret).entries()};
    auto const entities{entities_.view()};
    auto const targets{entities.target_ids()};
    for (auto const& result : inputs.beam_results) {
        if (result.source.entity_type() != EntityType::Turret) {
            continue;
        }

        auto const row{handles[result.source.index()].index()};
        if (result.hit.is_valid()) {
            in_contact[row] = 1;
        } else {
            targets[row] = {};
        }
    }

    // Both rates use the same integer tick units so a full burst or cooldown ends on its last tick.
    auto const burst_ticks{std::ceil(config_.beam_burst_seconds.get() * inputs.tick_rate)};
    auto const cooldown_ticks{std::ceil(config_.beam_cooldown_seconds.get() * inputs.tick_rate)};
    auto const full_heat{burst_ticks * cooldown_ticks};
    auto const heat{entities.beam_heat()};
    auto const overheated{entities.beam_overheated()};
    auto const weapons{entities.weapons()};
    for (std::uint32_t row{}; row < count; ++row) {
        if (weapons[row] != TurretWeapon::Beam) {
            continue;
        }

        if (in_contact[row]) {
            heat[row] = std::min(full_heat, heat[row] + cooldown_ticks);
            if (heat[row] == full_heat) {
                overheated[row] = 1;
            }
        } else {
            heat[row] = std::max(0.0, heat[row] - burst_ticks);
            if (heat[row] == 0.0) {
                overheated[row] = 0;
            }
        }
    }
}
auto Sim::disengage_radius() const -> float {
    return config_.detection_radius * 1.2f;
}

/* **************************************** */
// Checks
/* **************************************** */
} // namespace turrets
