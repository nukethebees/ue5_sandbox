#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/kill_count.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/player/flight_controller_state.h>
#include <ioj/sim/player/laser_firing_state.h>
#include <ioj/sim/player/phase_inputs.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/sim/player/player_flight_intent.h>
#include <ioj/sim/player/player_presentation_state.h>
#include <ioj/sim/player/player_resource_state.h>
#include <ioj/sim/player/player_sim_config.h>
#include <ioj/sim/player/ship_laser_mode.h>
#include <ioj/sim/player/space_ship_common.h>
#include <ioj/sim/player/trigger_mode.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/transform3f.h>
#include <ioj/vector_value_math.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct LevelSim;
class EntityLedger;
struct EntityTables;
}

namespace ioj::sim::player {
class InitialisationInterface;
class PreparationInterface;
class ThinkingInterface;
class ActionInterface;
class ResolutionInterface;

struct PlayerSpawnData {
    PlayerSimConfig config;
    Team team{Team::White};

    Transform3f transform{Transform3f{}};
    Transform3f body_transform{Transform3f{}};
    Transform3f left_socket{Transform3f{}};
    Transform3f right_socket{Transform3f{}};
    Transform3f middle_socket{Transform3f{}};

    ShipLaserMode laser_mode{ShipLaserMode::Single};
    ShipTriggerMode laser_trigger_mode{ShipTriggerMode::Burst3};

    ShipHealth health{Health{1000}};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
// Simulate the controlled ship from player commands.
struct Sim {
    using CooldownTicks = SimTick::value_type;

    /* **************************************** */
    // Construction and configuration
    /* **************************************** */
    Sim(std::pmr::memory_resource& memory);
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    auto controller_state() const noexcept -> FlightControllerState const& { return controller_; }

    auto presentation_state() const noexcept -> PlayerPresentationState const& {
        return presentation_;
    }

    /* **************************************** */
    // Health and status
    /* **************************************** */
    void add_health(Health delta);
    [[nodiscard]] auto health(EntityTables const& tables) const -> ShipHealth;
    [[nodiscard]] auto is_alive(EntityTables const& tables) const -> bool;

    auto energy() const -> float;
    auto laser_effective_range() const noexcept -> float;

    /* **************************************** */
    // Sim state
    /* **************************************** */
    EntityId unique_entity_id;

    Transform3f left_socket{Transform3f{}};
    Transform3f right_socket{Transform3f{}};
    Transform3f middle_socket{Transform3f{}};

    ShipLaserMode laser_mode{ShipLaserMode::Single};
    CooldownTicks laser_cooldown_period_{};
    CooldownTicks missile_cooldown_period_{};
    CooldownTicks laser_cooldown_{};
    CooldownTicks missile_cooldown_{};
    std::int32_t lasers_fired_this_burst{0};
    std::int32_t lasers_per_burst{3};
    LaserFiringState laser_firing_mode{LaserFiringState::idle};
  private:
    /* **************************************** */
    // Tick phases
    /* **************************************** */
    void initialise(PlayerSpawnData const& spawn,
                    EntityLedger& ledger,
                    EntityTables& tables,
                    SimClock const& clock,
                    float missile_cooldown);
    void prepare_tick(float dt);
    void think(float dt, EntityTables const& tables, PlayerEvents& events);
    void apply_movement(ActionInputs inputs);
    void resolve_damage_events(ResolutionInputs inputs, EntityTables& tables);
    void retire(EntityTables& tables, std::span<EntityId const> removals);

    /* **************************************** */
    // Movement
    /* **************************************** */
    void reset_speed_responses(float speed);
    void update_body_orientation(float dt);
    void apply_inputs(float speed, PlayerEvents& events);
    void update_boost_brake(float dt, float speed, PlayerEvents& events);
    void update_propulsion_action(float speed, PlayerEvents& events);

    /* **************************************** */
    // Weapons
    /* **************************************** */
    void set_laser_mode(LaserFiringState mode) noexcept;
    void update_laser_firing();
    void fire_laser();
    void fire_lasers_from(ActionInputs inputs,
                          Vector3f velocity,
                          std::span<Transform3f const> fire_points);

    /* **************************************** */
    // Dependencies and internal state
    /* **************************************** */
    friend InitialisationInterface, PreparationInterface, ThinkingInterface, ActionInterface,
        ResolutionInterface, sim::LevelSim;

    FlightControllerState controller_{};
    PlayerResourceState resources_{};
    PlayerPresentationState presentation_{};
    PlayerFlightIntent flight_intent_{};
    bool fire_requested_{};
    enum class SecondaryFire : std::uint8_t { Idle, Requested };
    SecondaryFire secondary_fire_{};
    PlayerSimConfig config_{};
    Health max_health_{};
    PlayerInputEvents input_queue_;
    std::pmr::vector<Health> health_changes_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace ioj::sim::player
