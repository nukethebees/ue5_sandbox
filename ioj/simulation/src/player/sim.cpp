#include "ioj/sim/player/sim.h"

#include <ioj/diagnostics.h>
#include <ioj/frame_array.h>
#include <ioj/quaternion.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/vector_projections.h>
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
namespace {
auto lasers_per_burst(ShipTriggerMode const trigger) -> std::int32_t {
    switch (trigger) {
        case ShipTriggerMode::Single:
            return 1;
        case ShipTriggerMode::Burst3:
            return 3;
        case ShipTriggerMode::FullAuto:
            return std::numeric_limits<std::int32_t>::max();
        default:
            fatal_error("Invalid player laser trigger mode.");
    }
}
}

Sim::Sim(std::pmr::memory_resource& memory,
         PlayerSpawnData const& spawn,
         SimClock const& clock,
         float missile_cooldown)
    : config_{spawn.config}
    , max_health_{spawn.health.max_health}
    , left_socket_{spawn.left_socket}
    , right_socket_{spawn.right_socket}
    , middle_socket_{spawn.middle_socket}
    , laser_mode_{spawn.laser_mode}
    , lasers_per_burst_{lasers_per_burst(spawn.laser_trigger_mode)}
    , laser_cooldown_period_{clock
                                 .duration_to_tick_period(
                                     Duration::make(config_.laser.fire_cooldown))
                                 .get()}
    , missile_cooldown_period_{clock.duration_to_tick_period(Duration::make(missile_cooldown))
                                   .get()}
    , presentation_{.body_transform = spawn.body_transform}
    , input_queue_{memory}
    , health_changes_{&memory} {}

void Sim::initialise(PlayerSpawnData const& spawn, EntityLedger& ledger, EntityTables& tables) {
    constexpr auto type{EntityType::PlayerShip};
    ledger.record_spawns(tables.teams(), type, spawn.team, {&entity_id_, 1});
    tables.append(type, entity_id_.index(), 1, spawn.health.health);

    auto& motion{tables.motion(type)};
    locations(motion).set(0, spawn.transform.location);
    velocities(motion).set(0, Vector3f{});

    auto& turning{tables.turning(type)};
    current(turning).set(0, spawn.transform.rotation);
    desired(turning).set(0, Quaternion4f{0.f, 0.f, 0.f, 0.f});
    turning.fractions()[0] = 0.f;

    resources_.thrust_energy = config_.thrust_energy_max;
    controller_.roll_angle = static_cast<float>(spawn.transform.rotator().roll);
    reset_speed_responses(0.f);
}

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
    auto const velocity{velocities(tables.motion(type))[0]};
    auto const orientations{tables.orientations(type)};
    auto const forward{rotate_vector(orientations[0], Vector3f{1.f, 0.f, 0.f})};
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
                lasers_fired_this_burst_ = 0;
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
    auto& health{tables.healths()[entity_id_]};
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
    auto const& motion{tables.motion(type)};
    auto const orientations{tables.orientations(type)};
    presentation_.final_transform = {orientations[0], locations(motion)[0]};
    presentation_.final_velocity = velocities(motion)[0];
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
    auto& motion{inputs.tables.motion(type)};
    auto const orientations{inputs.tables.orientations(type)};
    auto velocity{velocities(motion)[0]};
    RigidTransform3f world{orientations[0], locations(motion)[0]};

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
    locations(motion).set(0, world.location);
    velocities(motion).set(0, velocity);
    orientations.set(0, world.rotation);

    if (std::exchange(secondary_fire_, SecondaryFire::Idle) == SecondaryFire::Requested &&
        missile_cooldown_ == 0) {
        missile_cooldown_ = missile_cooldown_period_;
        auto const socket{middle_socket_ * presentation_.body_transform * world};
        inputs.missiles.request_launch(socket.location, socket.forward(), entity_id_);
    }
    if (!std::exchange(fire_requested_, false)) {
        return;
    }

    switch (laser_mode_) {
        case ShipLaserMode::Single: {
            std::array const points{middle_socket_ * presentation_.body_transform * world};
            fire_lasers_from(inputs, velocity, points);
            break;
        }
        case ShipLaserMode::Double:
        case ShipLaserMode::Hyper: {
            std::array const points{left_socket_ * presentation_.body_transform * world,
                                    right_socket_ * presentation_.body_transform * world};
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
    laser_firing_state_ = mode;
}

void Sim::update_laser_firing() {
    auto const cooldown_finished{laser_cooldown_ == 0};
    switch (laser_firing_state_) {
        case LaserFiringState::Idle: {
            break;
        }
        case LaserFiringState::Burst: {
            if (cooldown_finished) {
                fire_laser();
                laser_cooldown_ = laser_cooldown_period_;

                if (lasers_fired_this_burst_ >= lasers_per_burst_) {
                    set_laser_mode(LaserFiringState::Idle);
                }
            }
            break;
        }
    }
}

void Sim::fire_laser() {
    fire_requested_ = true;
    ++lasers_fired_this_burst_;
    laser_cooldown_ = laser_cooldown_period_;
}

void Sim::fire_lasers_from(ActionInputs const inputs,
                           Vector3f velocity,
                           std::span<RigidTransform3f const> const fire_points) {
    auto const laser_count{static_cast<std::uint32_t>(fire_points.size())};
    auto const [requests, first] = inputs.laser_simulation.append_spawn_requests(laser_count);
    auto const locations{sim::locations(requests).slice(first, laser_count)};
    auto const rotations{sim::rotations(requests).slice(first, laser_count)};
    auto const base_velocities{sim::base_velocities(requests).slice(first, laser_count)};

    // Rotation can put the sockets inside the player's world AABB.
    constexpr float laser_clearance_cm{150.f};
    for (std::uint32_t i{}; i < laser_count; ++i) {
        auto const& socket{fire_points[i]};
        locations.set(i, Vector3f{socket.location} + socket.forward() * laser_clearance_cm);
        rotations.set(i, socket.rotation);
        base_velocities.set(i, velocity);
    }

    std::fill_n(requests.damages(first), laser_count, config_.laser.damage);
    std::fill_n(requests.speeds(first), laser_count, config_.laser.projectile_speed);
    std::fill_n(requests.max_distances(first), laser_count, config_.laser.max_distance);
    std::fill_n(requests.sources(first),
                laser_count,
                LaserSource{inputs.tables.teams()[entity_id_], EntityType::PlayerShip});
    std::fill_n(requests.instigator_ids(first), laser_count, entity_id_);
}

/* **************************************** */
// Health and status
/* **************************************** */
void Sim::add_health(Health const delta) {
    health_changes_.push_back(delta);
}

auto Sim::health(EntityTables const& tables) const -> ShipHealth {
    return {tables.healths()[entity_id_], max_health_};
}

auto Sim::is_alive(EntityTables const& tables) const -> bool {
    return entity_id_.is_valid() && sim::is_alive(tables.healths()[entity_id_]);
}

auto Sim::energy() const -> float {
    return resources_.thrust_energy / config_.thrust_energy_max;
}

auto Sim::laser_effective_range() const noexcept -> float {
    return config_.laser.max_distance;
}

} // namespace player
