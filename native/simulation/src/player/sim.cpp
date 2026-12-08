#include "ioj/sim/player/sim.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/frame_array.h>
#include <ioj/quaternion.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/ordnance/missile_launch.h>
#include <ioj/sim/ordnance/sim.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/profiling.h>
#include <ioj/transform3d.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>

namespace ioj::sim::player::player_movement {
auto interpolate_to(double const current, double const target, float const dt, double const speed)
    -> double {
    if (speed <= 0.f) {
        return target;
    }

    auto const distance{target - current};
    if (distance * distance < 1.e-8) {
        return target;
    }

    return current + distance * std::clamp(static_cast<double>(dt) * speed, 0.0, 1.0);
}

auto interpolate_pose(Transform3d const& start, Transform3d const& end, double const fraction)
    -> Transform3d {
    auto const end_weight{dot(start.rotation, end.rotation) < 0.0 ? -fraction : fraction};
    auto const rotation{start.rotation.components * (1.0 - fraction) +
                        end.rotation.components * end_weight};
    return {normalized(Quaternion4d{rotation}),
            start.location + (end.location - start.location) * fraction,
            start.scale};
}

}
namespace ioj::sim::player {
/* **************************************** */
// Construction and configuration
/* **************************************** */
// Level initialisation
void Sim::initialise(PlayerSpawnData const& spawn,
                     EntityTables& tables,
                     EntityLedger& ledger,
                     SimClock const& clock) {
    config_ = spawn.config;
    team = spawn.team;

    scale_ = spawn.transform.scale;
    presentation_.body_transform = spawn.body_transform;
    left_socket = spawn.left_socket;
    right_socket = spawn.right_socket;
    middle_socket = spawn.middle_socket;
    laser_mode = spawn.laser_mode;
    laser_trigger_mode = spawn.laser_trigger_mode;
    max_health_ = spawn.health.max_health;
    ledger.record_spawns(EntityType::PlayerShip, team, spawn.health.health, {&unique_entity_id, 1});
    auto const initial_health{spawn.health.health};
    tables.health.initialise_entities<EntityType::PlayerShip>({&unique_entity_id, 1},
                                                              initial_health);

    SANDBOX_PROFILE_SCOPE("PlayerShipSim::initialise");

    tables.locations.initialise(unique_entity_id, Vector3f{spawn.transform.location});
    tables.velocities.initialise(unique_entity_id);
    tables.orientations.initialise(unique_entity_id, Quaternion4f{spawn.transform.rotation});
    resources_.thrust_energy = config_.thrust_energy_max;
    controller_ = {};
    controller_.roll_angle = static_cast<float>(spawn.transform.rotator().roll);
    planned_state_ = {physical_state(), controller_, resources_, presentation_};
    reset_speed_responses(planned_state_);
    controller_ = planned_state_.controller;

    set_laser_mode(LaserFiringState::idle);
    set_laser_trigger_mode(laser_trigger_mode);

    if (spawn.sample_speed) {
        configure_speed_sampling(clock);
    }
}
Sim::Sim(EntityTables& tables, std::pmr::memory_resource& memory)
    : speed_samples{&memory}
    , tables_{tables}
    , input_queue_{memory}
    , health_changes_{&memory} {}

/* **************************************** */
// Tick phases
/* **************************************** */
// Preparation
void Sim::update_entity_lookup_table(EntityTables& tables, [[maybe_unused]] SimClock const& clock) {
    assert(is_preparation_mutation_allowed(clock));

    tables.publish<EntityType::PlayerShip>({&unique_entity_id, 1}, {&team, 1}, max_health_);
}
void Sim::prepare_tick(float const dt, EntityTables& tables, SimClock const& clock) {
    SANDBOX_PROFILE_SCOPE("PlayerShipSim::prepare_tick");

    controller_.elapsed_since_spawn += dt;

    if (!speed_samples.empty()) {
        --speed_sample_ticks_remaining;
        if (speed_sample_ticks_remaining <= 0) {
            sample_speed(clock);
            speed_sample_ticks_remaining = speed_sample_tick_period;
        }
    }

    update_entity_lookup_table(tables, clock);
}

// Thinking
void Sim::think(float const dt, PlayerEvents& events) {
    planned_state_ = {physical_state(), controller_, resources_, presentation_};
    auto& state{planned_state_};
    SANDBOX_PROFILE_PHASE("PlayerShipSim::think");

    apply_inputs(state, events);
    update_boost_brake(dt, state, events);
    update_body_orientation(dt, state);
    update_movement(dt, state);
}
void Sim::apply_inputs(PlayerSimulationState& state, PlayerEvents& events) {
    auto const input{input_queue_.view()};
    flight_intent_.pitch = input.pitch;
    flight_intent_.yaw = input.yaw;
    flight_intent_.accelerator = input.accelerator;

    for (auto const event : input.events) {
        switch (event) {
            case PlayerInputKind::UpgradeLaser:
                upgrade_laser();
                continue;
            case PlayerInputKind::NextTriggerMode:
                select_next_laser_trigger_mode();
                continue;
            case PlayerInputKind::PreviousTriggerMode:
                select_previous_laser_trigger_mode();
                continue;
            case PlayerInputKind::SelectSingle:
                set_laser_trigger_mode(ShipTriggerMode::Single);
                continue;
            case PlayerInputKind::SelectBurst3:
                set_laser_trigger_mode(ShipTriggerMode::Burst3);
                continue;
            case PlayerInputKind::SelectFullAuto:
                set_laser_trigger_mode(ShipTriggerMode::FullAuto);
                continue;
            case PlayerInputKind::BoostPressed:
                flight_intent_.held.set_boost(true);
                break;
            case PlayerInputKind::BoostReleased:
                flight_intent_.held.set_boost(false);
                break;
            case PlayerInputKind::BrakePressed:
                flight_intent_.held.set_brake(true);
                break;
            case PlayerInputKind::BrakeReleased:
                flight_intent_.held.set_brake(false);
                break;
            case PlayerInputKind::EmergencyBrakePressed:
                flight_intent_.held.set_emergency_brake(true);
                break;
            case PlayerInputKind::EmergencyBrakeReleased:
                flight_intent_.held.set_emergency_brake(false);
                break;
            case PlayerInputKind::MissilePressed:
                fatal_error("Missile presses must be consumed during Preparation.");
            case PlayerInputKind::FirePressed:
                set_laser_mode(LaserFiringState::burst);
                lasers_fired_this_burst = 0;
                laser_shot_cooldown = 0.f;
                continue;
            case PlayerInputKind::FireReleased:
                set_laser_mode(LaserFiringState::idle);
                continue;
        }

        update_propulsion_action(state, events);
    }

    input_queue_.clear_events();
}
void Sim::generate_fire_commands(double const dt) {
    SANDBOX_PROFILE_PHASE("PlayerShipSim::generate_fire_commands");
    if (laser_firing_mode == LaserFiringState::idle) {
        fire_volleys_ = {};
        return;
    }

    auto const full_auto{laser_trigger_mode == ShipTriggerMode::FullAuto};
    auto const remaining{lasers_per_burst - std::min(lasers_fired_this_burst, lasers_per_burst)};
    auto const limit{full_auto ? std::numeric_limits<std::uint32_t>::max() : remaining};
    fire_volleys_ =
        schedule_volleys(laser_shot_cooldown, dt, config_.laser.seconds_between_rounds(), limit);
    lasers_fired_this_burst += std::min(fire_volleys_.count, remaining);
    if (!full_auto && lasers_fired_this_burst >= lasers_per_burst) {
        set_laser_mode(LaserFiringState::idle);
    }
}

// Action
void Sim::apply_movement(ActionInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("PlayerShipSim::apply_movement");
    if (fire_volleys_.count > 0) {
        switch (laser_mode) {
            case ShipLaserMode::Single:
                materialize_fire_commands(inputs, {&middle_socket, 1});
                break;
            case ShipLaserMode::Double:
            case ShipLaserMode::Hyper: {
                std::array const sockets{left_socket, right_socket};
                materialize_fire_commands(inputs, sockets);
                break;
            }
            default:
                fatal_error("Unhandled player laser mode.");
        }
    }

    tables_.velocities.view<EntityType::PlayerShip>().set(
        unique_entity_id, Vector3f{planned_state_.physical.velocity});
    tables_.orientations.view<EntityType::PlayerShip>().set(
        unique_entity_id, Quaternion4f{planned_state_.physical.transform.rotation});
    resources_ = planned_state_.resources;
    presentation_ = planned_state_.presentation;
    controller_ = planned_state_.controller;
}

// Resolution
void Sim::resolve_damage_events(ResolutionInputs const inputs) {

    SANDBOX_PROFILE_SCOPE("PlayerShipSim::resolve_damage_events");

    auto const damage_events{inputs.damage.queue.events_for(EntityType::PlayerShip)};
    auto& health_table{inputs.health_table};
    auto const original_health{health_table.health(unique_entity_id)};
    auto health{original_health};
    for (auto const delta : health_changes_) {
        if (is_dead(health)) {
            break;
        }
        health = std::min(Health{health.value() + delta.value()}, max_health_);
    }

    health_changes_.clear();
    EntityId killer{};
    auto const damage_count{damage_events.num()};
    auto const damage_amounts{damage_events.damage_amounts()};
    auto const instigators{damage_events.instigators()};
    for (std::uint32_t event_index{}; event_index < damage_count; ++event_index) {
        auto const element{static_cast<std::size_t>(event_index)};
        if (is_dead(health)) {
            continue;
        }

        auto const requested_damage{damage_amounts[element]};
        if (requested_damage == 0) {
            continue;
        }

        health = inputs.damage.apply(
            unique_entity_id, instigators[element], health, max_health_, requested_damage);
        if (is_dead(health)) {
            killer = instigators[element];
        }
    }

    health_table.set_health(unique_entity_id, health);

    if (sim::is_alive(original_health) && is_dead(health)) {
        inputs.deaths.add(killer.is_valid() ? DeathReason::Combat : DeathReason::Unknown,
                          unique_entity_id,
                          killer,
                          Vector3f{physical_state().transform.location});
    }
}

/* **************************************** */
// Movement
/* **************************************** */
auto Sim::target_speed() const noexcept -> float {
    switch (controller_.effective_action) {
        case BoostBrakeState::Boost:
            return config_.boost_speed;
        case BoostBrakeState::Brake:
        case BoostBrakeState::EmergencyBrake:
            return config_.brake_speed;
        default:
            return config_.cruise_speed;
    }
}

void Sim::reset_speed_responses(PlayerSimulationState& state) const noexcept {
    auto& controller{state.controller};
    auto const speed{
        static_cast<float>(dot(state.physical.velocity, state.physical.transform.forward()))};
    auto const target{controller.effective_action == BoostBrakeState::Boost ? config_.boost_speed
                                                                            : config_.cruise_speed};
    controller.speed_response.reset(
        config_.response_settling_time, config_.response_damping_ratio, speed, target);
    controller.brake_response.reset(
        config_.response_settling_time, config_.response_damping_ratio, 0.f, 1.f);
}

void Sim::update_movement(float const dt, PlayerSimulationState& state) const noexcept {
    auto& physical{state.physical};
    auto& controller{state.controller};
    auto const pitch{static_cast<double>(flight_intent_.pitch * config_.turn_rate) * dt};
    auto const yaw{static_cast<double>(flight_intent_.yaw * config_.turn_rate) * dt};
    physical.transform.rotation =
        physical.transform.rotation * to_quaternion(Rotator3d{pitch, yaw, 0.0});
    normalize(physical.transform.rotation);
    auto rotation{physical.transform.rotator()};
    if (controller.elapsed_since_spawn < config_.roll_level_delay) {
        controller.roll_angle = static_cast<float>(rotation.roll);
    } else {
        auto const step{config_.roll_level_rate * dt};
        controller.roll_angle =
            std::clamp(0.f, controller.roll_angle - step, controller.roll_angle + step);
        rotation.roll = controller.roll_angle;
    }

    physical.transform.rotation = to_quaternion(rotation);

    auto const action{controller.effective_action};
    auto const forward{physical.transform.forward()};
    auto const limit{action == BoostBrakeState::Boost ? config_.boost_speed.get()
                                                      : config_.cruise_speed.get()};
    if (action == BoostBrakeState::Brake || action == BoostBrakeState::EmergencyBrake) {
        auto const speed{static_cast<float>(size(physical.velocity))};
        if (speed > config_.brake_speed) {
            auto const engagement{std::clamp(controller.brake_response.update(dt), 0.f, 1.f)};
            auto const deceleration{action == BoostBrakeState::EmergencyBrake
                                        ? config_.emergency_brake_deceleration
                                        : config_.brake_deceleration};
            physical.velocity =
                physical.velocity *
                (std::max(config_.brake_speed.get(), speed - deceleration * engagement * dt) /
                 speed);
        }
    } else {
        auto const speed{std::clamp(controller.speed_response.update(dt), 0.f, limit)};
        physical.velocity +=
            forward * (speed - static_cast<float>(dot(physical.velocity, forward)));
    }

    physical.velocity = forward * std::min(size(physical.velocity), static_cast<double>(limit));
    physical.transform.location += physical.velocity * dt;
}

void Sim::update_body_orientation(float const dt, PlayerSimulationState& state) {
    auto& presentation{state.presentation};
    auto const current_rotation{presentation.body_transform.rotator()};
    auto const target_pitch{flight_intent_.pitch * config_.pitch_angle_max};
    auto const new_pitch{player_movement::interpolate_to(
        current_rotation.pitch, target_pitch, dt, config_.pitch_speed)};

    auto const target_yaw{flight_intent_.yaw * config_.yaw_angle_max};
    auto const new_yaw{
        player_movement::interpolate_to(current_rotation.yaw, target_yaw, dt, config_.yaw_speed)};

    auto const turn_target{flight_intent_.yaw * config_.turn_bank_angle_max};
    auto const turn_speed{flight_intent_.yaw * config_.turn_bank_speed};
    auto const roll_speed{std::max(config_.turn_bank_speed, std::abs(turn_speed))};
    auto const new_roll{
        player_movement::interpolate_to(current_rotation.roll, turn_target, dt, roll_speed)};
    presentation.body_transform.rotation = to_quaternion(Rotator3d{new_pitch, new_yaw, new_roll});
}

void Sim::update_boost_brake(float const dt, PlayerSimulationState& state, PlayerEvents& events) {
    auto& controller{state.controller};
    auto& resources{state.resources};
    update_propulsion_action(state, events);

    auto energy_change{config_.energy_recharge.get()};
    switch (controller.effective_action) {
        case BoostBrakeState::None:
            break;
        case BoostBrakeState::Brake:
            energy_change = -config_.brake_energy_drain;
            break;
        case BoostBrakeState::Boost:
            energy_change = -config_.boost_energy_drain;
            break;
        case BoostBrakeState::EmergencyBrake:
            energy_change = -config_.brake_energy_drain;
            break;
    }

    resources.thrust_change_rate = energy_change * config_.thrust_energy_max;
    resources.thrust_energy += dt * resources.thrust_change_rate;
    resources.thrust_energy =
        std::clamp<float>(resources.thrust_energy, 0.f, config_.thrust_energy_max);
    if (resources.thrust_energy <= 0.f) {
        update_propulsion_action(state, events);
    }
}

void Sim::update_propulsion_action(PlayerSimulationState& state, PlayerEvents& events) {
    auto const has_energy = [&state](float const drain) {
        return drain == 0.f || state.resources.thrust_energy > 0.f;
    };
    auto action{BoostBrakeState::None};
    if (flight_intent_.held.emergency_brake() && has_energy(config_.brake_energy_drain)) {
        action = BoostBrakeState::EmergencyBrake;
    } else if (flight_intent_.held.brake() && has_energy(config_.brake_energy_drain)) {
        action = BoostBrakeState::Brake;
    } else if ((flight_intent_.held.boost() || flight_intent_.accelerator > 0.f) &&
               has_energy(config_.boost_energy_drain)) {
        action = BoostBrakeState::Boost;
    }

    if (action == BoostBrakeState::Boost &&
        state.controller.effective_action != BoostBrakeState::Boost) {
        events.push_back(PlayerEventKind::BoostStarted);
    } else if (action != BoostBrakeState::Boost &&
               state.controller.effective_action == BoostBrakeState::Boost) {
        events.push_back(PlayerEventKind::BoostStopped);
    }

    if (action != state.controller.effective_action) {
        state.controller.effective_action = action;
        reset_speed_responses(state);
    }
}

/* **************************************** */
// Weapons
/* **************************************** */

void Sim::set_laser_mode(LaserFiringState const mode) noexcept {
    laser_firing_mode = mode;
}

auto Sim::press_missile(ordnance::Sim& ordnance_sim) -> std::optional<ordnance::MissileLaunch> {
    if (ordnance_sim.missile_active(launched_missile_)) {
        ordnance_sim.request_detonation(std::exchange(launched_missile_, EntityId{}));
        return std::nullopt;
    }

    return ordnance::MissileLaunch{
        .launcher = unique_entity_id,
        .target = {},
        .muzzle = get_middle_socket(),
        .team = team,
        .inherited_velocity =
            tables_.velocities.const_view<EntityType::PlayerShip>()[unique_entity_id],
    };
}

void Sim::materialize_fire_commands(ActionInputs const inputs,
                                    std::span<Transform3d const> const sockets) {
    auto const volley_count{fire_volleys_.count};
    auto const laser_count{static_cast<std::uint64_t>(volley_count) * sockets.size()};
    assert(std::in_range<std::uint32_t>(laser_count));
    auto const laser_columns{
        inputs.laser_simulation.append_spawn_requests(static_cast<std::uint32_t>(laser_count))};
    auto const locations{laser_columns.view_locations().resolve()};
    auto const rotations{laser_columns.view_rotations().resolve()};
    auto const base_velocities{laser_columns.view_base_velocities().resolve()};
    auto const fire_offsets{laser_columns.fire_offsets()};

    auto const start_ship{physical_state().transform};
    auto const velocity{Vector3f{planned_state_.physical.velocity}};
    auto const last_offset{std::nextafter(inputs.dt, 0.f)};
    std::uint32_t row{};
    for (std::uint32_t volley{}; volley < volley_count; ++volley) {
        auto const offset{std::min(static_cast<float>(fire_volleys_.offset(volley)), last_offset)};
        auto const fraction{static_cast<double>(offset) / inputs.dt};
        auto const ship{player_movement::interpolate_pose(
            start_ship, planned_state_.physical.transform, fraction)};
        auto const body{
            player_movement::interpolate_pose(presentation_.body_transform,
                                              planned_state_.presentation.body_transform,
                                              fraction) *
            ship};
        for (auto const& socket : sockets) {
            auto const muzzle{socket * body};
            set_vector(locations, row, Vector3f{muzzle.location});
            set_rotation(rotations, row, Rotator3f{muzzle.rotator()});
            set_vector(base_velocities, row, velocity);
            fire_offsets[row] = offset;
            ++row;
        }

        inputs.events.push_back(PlayerEventKind::ShotFired);
    }

    std::ranges::fill(laser_columns.damages(), config_.laser.damage);
    std::ranges::fill(laser_columns.speeds(), config_.laser.projectile_speed);
    std::ranges::fill(laser_columns.max_distances(), config_.laser.max_distance);
    std::ranges::fill(laser_columns.sources(), LaserSource{team, EntityType::PlayerShip});
    std::ranges::fill(laser_columns.instigator_ids(), unique_entity_id);
}

void Sim::upgrade_laser() noexcept {
    if (laser_mode == ShipLaserMode::Single) {
        laser_mode = ShipLaserMode::Double;
    } else if (laser_mode == ShipLaserMode::Double) {
        laser_mode = ShipLaserMode::Hyper;
    }
}

void Sim::select_next_laser_trigger_mode() noexcept {
    set_laser_trigger_mode(static_cast<ShipTriggerMode>(
        (static_cast<unsigned>(laser_trigger_mode) + 1) % enum_count<ShipTriggerMode>()));
}

void Sim::select_previous_laser_trigger_mode() noexcept {
    set_laser_trigger_mode(static_cast<ShipTriggerMode>(
        (static_cast<unsigned>(laser_trigger_mode) + enum_count<ShipTriggerMode>() - 1) %
        enum_count<ShipTriggerMode>()));
}

void Sim::set_laser_trigger_mode(ShipTriggerMode const value) noexcept {
    laser_trigger_mode = value;
    switch (laser_trigger_mode) {
        default: {
            fatal_error("Invalid player laser trigger mode.");
        }
        case ShipTriggerMode::Single: {
            lasers_per_burst = 1;
            break;
        }
        case ShipTriggerMode::Burst3: {
            lasers_per_burst = 3;
            break;
        }
        case ShipTriggerMode::FullAuto: {
            lasers_per_burst = std::numeric_limits<decltype(lasers_per_burst)>::max();
            break;
        }
    }
}

/* **************************************** */
// Health and status
/* **************************************** */
void Sim::add_health(Health const delta) {
    health_changes_.push_back(delta);
}

auto Sim::health(HealthTable const& health_table) const -> ShipHealth {
    return {health_table.health(unique_entity_id), max_health_};
}

auto Sim::is_alive(HealthTable const& health_table) const -> bool {
    return unique_entity_id.is_valid() && sim::is_alive(health_table.health(unique_entity_id));
}

auto Sim::speed() const noexcept -> float {
    return static_cast<float>(size(physical_state().velocity));
}

auto Sim::energy() const -> float {
    return resources_.thrust_energy / config_.thrust_energy_max;
}

auto Sim::get_middle_socket() const -> Transform3d {
    return middle_socket * presentation_.body_transform * physical_state().transform;
}

auto Sim::physical_state() const noexcept -> PhysicalMovementState {
    return {
        {Quaternion4d{tables_.orientations.const_view<EntityType::PlayerShip>()[unique_entity_id]},
         Vector3d{tables_.locations.const_view<EntityType::PlayerShip>()[unique_entity_id]},
         scale_},
        Vector3d{tables_.velocities.const_view<EntityType::PlayerShip>()[unique_entity_id]}};
}
auto Sim::laser_effective_range() const noexcept -> float {
    return config_.laser.max_distance;
}

/* **************************************** */
// Diagnostics
/* **************************************** */
void Sim::sample_speed(SimClock const& clock) {
    speed_samples[speed_sample_index] = {std::clamp(clock.simulation_time(), 0.0, 1e9),
                                         std::clamp(size(physical_state().velocity), 0.0, 100e3)};
    ++speed_sample_index;
    if (speed_sample_index >= speed_sample_max) {
        speed_sample_index = 0;
    }
}

void Sim::configure_speed_sampling(SimClock const& clock) {
    static constexpr double sample_rate_hz{60.0};
    static constexpr double sample_window_seconds{5.0};
    std::int32_t const sample_tick_period{
        clock.frequency_to_tick_period<std::int32_t>(Frequency::make(sample_rate_hz))};
    SimTick const sample_window_ticks{
        clock.duration_to_tick_period(Duration::make(sample_window_seconds))};

    auto const sample_count{(sample_window_ticks.value() + sample_tick_period - 1) /
                            sample_tick_period};
    assert(std::in_range<std::uint32_t>(sample_count));

    speed_sample_index = 0;
    speed_sample_max = static_cast<std::uint32_t>(sample_count);
    speed_sample_tick_period = static_cast<std::int32_t>(sample_tick_period);
    speed_sample_ticks_remaining = speed_sample_tick_period;
    speed_samples.assign(static_cast<std::size_t>(speed_sample_max), Vector2d{});
}
} // namespace player
