#pragma once
#include <ioj/kill_count.h>
#include <ioj/levels/team.h>
#include <ioj/rigid_transform3f.h>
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

struct PlayerSpawnData {
    PlayerSimConfig config;
    Team team{Team::White};

    RigidTransform3f transform{};
    RigidTransform3f body_transform{};
    RigidTransform3f left_socket{};
    RigidTransform3f right_socket{};
    RigidTransform3f middle_socket{};

    ShipLaserMode laser_mode{ShipLaserMode::Single};
    ShipTriggerMode laser_trigger_mode{ShipTriggerMode::Burst3};

    ShipHealth health{Health{1000}};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
// Simulate the controlled ship from player commands.
class Sim {
  public:
    /* **************************************** */
    // Construction and configuration
    /* **************************************** */
    Sim(std::pmr::memory_resource& memory);
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    auto entity_id() const noexcept -> EntityId { return entity_id_; }
    auto middle_socket() const noexcept -> RigidTransform3f const& { return middle_socket_; }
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

  private:
    using CooldownTicks = SimTick::value_type;
    enum class SecondaryFire : std::uint8_t { Idle, Requested };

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
    void apply_health_changes(EntityTables& tables);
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
                          std::span<RigidTransform3f const> fire_points);

    /* **************************************** */
    // Dependencies and internal state
    /* **************************************** */
    friend InitialisationInterface, PreparationInterface, ThinkingInterface, ActionInterface,
        sim::LevelSim;

    PlayerSimConfig config_{};
    Health max_health_{};
    RigidTransform3f left_socket_{};
    RigidTransform3f right_socket_{};
    RigidTransform3f middle_socket_{};
    ShipLaserMode laser_mode_{ShipLaserMode::Single};
    std::int32_t lasers_per_burst_{3};
    CooldownTicks laser_cooldown_period_{};
    CooldownTicks missile_cooldown_period_{};

    EntityId entity_id_{};
    FlightControllerState controller_{};
    PlayerResourceState resources_{};
    PlayerPresentationState presentation_{};
    PlayerFlightIntent flight_intent_{};

    CooldownTicks laser_cooldown_{};
    CooldownTicks missile_cooldown_{};
    std::int32_t lasers_fired_this_burst_{0};
    LaserFiringState laser_firing_state_{LaserFiringState::Idle};
    bool fire_requested_{};
    SecondaryFire secondary_fire_{};

    PlayerInputEvents input_queue_;
    std::pmr::vector<Health> health_changes_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace ioj::sim::player
