#include "ioj/sim/player/sim.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/frame_array.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/transform3f.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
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

}
namespace ioj::sim::player {
/* **************************************** */
// Construction and configuration
/* **************************************** */
// Level initialisation
void Sim::initialise(PlayerSpawnData const& spawn,
                     EntityLedger& ledger,
                     EntityTables& tables,
                     SimClock const& clock,
                     float missile_cooldown) {
    config_ = spawn.config;
    laser_cooldown_period_ =
        clock.duration_to_tick_period(Duration::make(config_.laser.fire_cooldown));
    missile_cooldown_period_ = clock.duration_to_tick_period(Duration::make(missile_cooldown));

    presentation_.spawn_scale = spawn.transform.scale;
    presentation_.body_transform = spawn.body_transform;
    left_socket = spawn.left_socket;
    right_socket = spawn.right_socket;
    middle_socket = spawn.middle_socket;
    laser_mode = spawn.laser_mode;
    max_health_ = spawn.health.max_health;

    constexpr auto type{EntityType::PlayerShip};
    ledger.record_spawns(tables.teams(), type, spawn.team, {&unique_entity_id, 1});
    tables.append(type, unique_entity_id.index(), 1, spawn.health.health);

    auto const motion{tables.motion(type)};
    set_vector(motion.locations(), 0, spawn.transform.location);
    set_vector(motion.velocities(), 0, Vector3f{});
    auto const orientations{tables.orientations(type)};
    orientations.xs()[0] = spawn.transform.rotation.x();
    orientations.ys()[0] = spawn.transform.rotation.y();
    orientations.zs()[0] = spawn.transform.rotation.z();
    orientations.ws()[0] = spawn.transform.rotation.w();

    resources_.thrust_energy = config_.thrust_energy_max;
    controller_.roll_angle = static_cast<float>(spawn.transform.rotator().roll);
    reset_speed_responses(0.f);

    set_laser_mode(LaserFiringState::Idle);
    switch (spawn.laser_trigger_mode) {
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
Sim::Sim(std::pmr::memory_resource& memory)
    : input_queue_{memory}
    , health_changes_{&memory} {}

/* **************************************** */
// Tick phases
/* **************************************** */
// Preparation
void Sim::prepare_tick(float const dt) {
    SANDBOX_PROFILE_SCOPE("PlayerShipSim::prepare_tick");

    if (laser_cooldown_ > 0) {
        --laser_cooldown_;
    }
    if (missile_cooldown_ > 0) {
        --missile_cooldown_;
    }
    controller_.elapsed_since_spawn += dt;
}

// Thinking
void Sim::think(float const dt, EntityTables const& tables, PlayerEvents& events) {
    SANDBOX_PROFILE_SCOPE("PlayerShipSim::think");
    constexpr auto type{EntityType::PlayerShip};
    auto const velocity{vector_at(tables.motion(type).velocities(), 0)};
    auto const orientations{tables.orientations(type)};
    auto const forward{rotate_vector(
        Quaternion4f{
            orientations.xs()[0], orientations.ys()[0], orientations.zs()[0], orientations.ws()[0]},
        Vector3f{1.f, 0.f, 0.f})};
    auto const speed{dot(velocity, forward)};

    apply_inputs(speed, events);
    update_boost_brake(dt, speed, events);
    update_body_orientation(dt);
    update_laser_firing();
}
void Sim::apply_inputs(float speed, PlayerEvents& events) {
    auto const input{input_queue_.view()};
    flight_intent_.pitch = input.pitch;
    flight_intent_.yaw = input.yaw;
    flight_intent_.accelerator = input.accelerator;

    for (auto const event : input.events) {
        switch (event) {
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
            case PlayerInputKind::FireSecondaryPressed:
                secondary_fire_ = SecondaryFire::Requested;
                continue;
            case PlayerInputKind::FirePressed:
                set_laser_mode(LaserFiringState::Burst);
                lasers_fired_this_burst = 0;
                laser_cooldown_ = 0;
                continue;
            case PlayerInputKind::FireReleased:
                set_laser_mode(LaserFiringState::Idle);
                continue;
        }

        update_propulsion_action(speed, events);
    }

    input_queue_.clear_events();
}

// Resolution
void Sim::apply_health_changes(EntityTables& tables) {
    auto& health{tables.healths()[unique_entity_id]};
    for (auto const delta : health_changes_) {
        health = std::min(Health{health.value() + delta.value()}, max_health_);
        if (is_dead(health)) {
            break;
        }
    }

    health_changes_.clear();
}

void Sim::retire(EntityTables& tables, std::span<EntityId const> removals) {
    constexpr auto type{EntityType::PlayerShip};
    auto const motion{tables.motion(type)};
    auto const orientations{tables.orientations(type)};
    presentation_.final_transform = {
        Quaternion4f{
            orientations.xs()[0], orientations.ys()[0], orientations.zs()[0], orientations.ws()[0]},
        vector_at(motion.locations(), 0),
        presentation_.spawn_scale};
    presentation_.final_velocity = vector_at(motion.velocities(), 0);
    tables.remove(removals);
}

/* **************************************** */
// Movement
/* **************************************** */

void Sim::reset_speed_responses(float speed) {
    auto const target{controller_.effective_action == BoostBrakeState::Boost
                          ? config_.boost_speed
                          : config_.cruise_speed};
    controller_.speed_response.reset(
        config_.response_settling_time, config_.response_damping_ratio, speed, target);
    controller_.brake_response.reset(
        config_.response_settling_time, config_.response_damping_ratio, 0.f, 1.f);
}

// Action
void Sim::apply_movement(ActionInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("PlayerShipSim::apply_movement");
    constexpr auto type{EntityType::PlayerShip};
    auto const dt{inputs.dt};
    auto const motion{inputs.tables.motion(type)};
    auto const orientations{inputs.tables.orientations(type)};
    auto velocity{vector_at(motion.velocities(), 0)};
    Transform3f world{
        Quaternion4f{
            orientations.xs()[0], orientations.ys()[0], orientations.zs()[0], orientations.ws()[0]},
        vector_at(motion.locations(), 0),
        presentation_.spawn_scale};

    auto const pitch{static_cast<double>(flight_intent_.pitch * config_.turn_rate) * dt};
    auto const yaw{static_cast<double>(flight_intent_.yaw * config_.turn_rate) * dt};
    world.rotation = world.rotation * to_quaternion(Rotator3d{pitch, yaw, 0.0});
    normalize(world.rotation);
    auto rotation{world.rotator()};
    if (controller_.elapsed_since_spawn < config_.roll_level_delay) {
        controller_.roll_angle = static_cast<float>(rotation.roll);
    } else {
        auto const step{config_.roll_level_rate * dt};
        controller_.roll_angle =
            std::clamp(0.f, controller_.roll_angle - step, controller_.roll_angle + step);
        rotation.roll = controller_.roll_angle;
    }

    world.rotation = to_quaternion(rotation);

    auto const action{controller_.effective_action};
    auto const forward{world.forward()};
    auto const limit{action == BoostBrakeState::Boost ? config_.boost_speed.get()
                                                      : config_.cruise_speed.get()};
    if (action == BoostBrakeState::Brake || action == BoostBrakeState::EmergencyBrake) {
        auto const speed{static_cast<float>(size(velocity))};
        if (speed > config_.brake_speed) {
            auto const engagement{std::clamp(controller_.brake_response.update(dt), 0.f, 1.f)};
            auto const deceleration{action == BoostBrakeState::EmergencyBrake
                                        ? config_.emergency_brake_deceleration
                                        : config_.brake_deceleration};
            velocity = velocity * (std::max(config_.brake_speed.get(),
                                            speed - deceleration * engagement * dt) /
                                   speed);
        }
    } else {
        auto const speed{std::clamp(controller_.speed_response.update(dt), 0.f, limit)};
        velocity += forward * (speed - static_cast<float>(dot(velocity, forward)));
    }

    velocity = forward * std::min(size(velocity), limit);
    world.location += velocity * dt;
    set_vector(motion.locations(), 0, world.location);
    set_vector(motion.velocities(), 0, velocity);
    orientations.xs()[0] = world.rotation.x();
    orientations.ys()[0] = world.rotation.y();
    orientations.zs()[0] = world.rotation.z();
    orientations.ws()[0] = world.rotation.w();

    if (std::exchange(secondary_fire_, SecondaryFire::Idle) == SecondaryFire::Requested &&
        missile_cooldown_ == 0) {
        missile_cooldown_ = missile_cooldown_period_;
        auto const socket{middle_socket * presentation_.body_transform * world};
        inputs.missiles.request_launch(socket.location, socket.forward(), unique_entity_id);
    }
    if (!std::exchange(fire_requested_, false)) {
        return;
    }

    switch (laser_mode) {
        case ShipLaserMode::Single: {
            std::array const points{middle_socket * presentation_.body_transform * world};
            fire_lasers_from(inputs, velocity, points);
            break;
        }
        case ShipLaserMode::Double:
        case ShipLaserMode::Hyper: {
            std::array const points{left_socket * presentation_.body_transform * world,
                                    right_socket * presentation_.body_transform * world};
            fire_lasers_from(inputs, velocity, points);
            break;
        }
        default:
            fatal_error("Unhandled player laser mode.");
    }
}

void Sim::update_body_orientation(float const dt) {
    auto const current_rotation{presentation_.body_transform.rotator()};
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
    presentation_.body_transform.rotation = to_quaternion(Rotator3d{new_pitch, new_yaw, new_roll});
}

void Sim::update_boost_brake(float const dt, float speed, PlayerEvents& events) {
    update_propulsion_action(speed, events);

    auto energy_change{config_.energy_recharge.get()};
    switch (controller_.effective_action) {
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

    resources_.thrust_change_rate = energy_change * config_.thrust_energy_max;
    resources_.thrust_energy += dt * resources_.thrust_change_rate;
    resources_.thrust_energy =
        std::clamp<float>(resources_.thrust_energy, 0.f, config_.thrust_energy_max);
    if (resources_.thrust_energy <= 0.f) {
        update_propulsion_action(speed, events);
    }
}

void Sim::update_propulsion_action(float speed, PlayerEvents& events) {
    auto const has_energy = [this](float const drain) {
        return drain == 0.f || resources_.thrust_energy > 0.f;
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
        controller_.effective_action != BoostBrakeState::Boost) {
        events.push_back(PlayerEventKind::BoostStarted);
    } else if (action != BoostBrakeState::Boost &&
               controller_.effective_action == BoostBrakeState::Boost) {
        events.push_back(PlayerEventKind::BoostStopped);
    }

    if (action != controller_.effective_action) {
        controller_.effective_action = action;
        reset_speed_responses(speed);
    }
}

/* **************************************** */
// Weapons
/* **************************************** */

void Sim::set_laser_mode(LaserFiringState const mode) noexcept {
    laser_firing_mode = mode;
}

void Sim::update_laser_firing() {
    auto const cooldown_finished{laser_cooldown_ == 0};
    switch (laser_firing_mode) {
        case LaserFiringState::Idle: {
            break;
        }
        case LaserFiringState::Burst: {
            if (cooldown_finished) {
                fire_laser();
                laser_cooldown_ = laser_cooldown_period_;

                if (lasers_fired_this_burst >= lasers_per_burst) {
                    set_laser_mode(LaserFiringState::Idle);
                }
            }
            break;
        }
    }
}

void Sim::fire_laser() {
    fire_requested_ = true;
    ++lasers_fired_this_burst;
    laser_cooldown_ = laser_cooldown_period_;
}

void Sim::fire_lasers_from(ActionInputs const inputs,
                           Vector3f velocity,
                           std::span<Transform3f const> const fire_points) {
    auto const laser_count{static_cast<std::uint32_t>(fire_points.size())};
    auto const laser_columns{inputs.laser_simulation.append_spawn_requests(laser_count)};
    auto const locations{laser_columns.locations()};
    auto const rotations{laser_columns.rotations()};
    auto const rotations_xs{rotations.xs()};
    auto const rotations_ys{rotations.ys()};
    auto const rotations_zs{rotations.zs()};
    auto const rotations_ws{rotations.ws()};
    auto const base_velocities{laser_columns.base_velocities()};

    // Rotation can put the sockets inside the player's world AABB.
    constexpr float laser_clearance_cm{150.f};
    for (std::uint32_t i{}; i < laser_count; ++i) {
        auto const& socket{fire_points[i]};
        set_vector(locations, i, Vector3f{socket.location} + socket.forward() * laser_clearance_cm);
        rotations_xs[i] = socket.rotation.x();
        rotations_ys[i] = socket.rotation.y();
        rotations_zs[i] = socket.rotation.z();
        rotations_ws[i] = socket.rotation.w();
        set_vector(base_velocities, i, velocity);
    }

    std::ranges::fill(laser_columns.damages(), config_.laser.damage);
    std::ranges::fill(laser_columns.speeds(), config_.laser.projectile_speed);
    std::ranges::fill(laser_columns.max_distances(), config_.laser.max_distance);
    std::ranges::fill(laser_columns.sources(),
                      LaserSource{inputs.tables.teams()[unique_entity_id], EntityType::PlayerShip});
    std::ranges::fill(laser_columns.instigator_ids(), unique_entity_id);
}

/* **************************************** */
// Health and status
/* **************************************** */
void Sim::add_health(Health const delta) {
    health_changes_.push_back(delta);
}

auto Sim::health(EntityTables const& tables) const -> ShipHealth {
    return {tables.healths()[unique_entity_id], max_health_};
}

auto Sim::is_alive(EntityTables const& tables) const -> bool {
    return unique_entity_id.is_valid() && sim::is_alive(tables.healths()[unique_entity_id]);
}

auto Sim::energy() const -> float {
    return resources_.thrust_energy / config_.thrust_energy_max;
}

auto Sim::laser_effective_range() const noexcept -> float {
    return config_.laser.max_distance;
}

} // namespace player
