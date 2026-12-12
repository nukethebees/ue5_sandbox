#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/kill_count.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/player/flight_controller_state.h>
#include <ioj/sim/player/laser_firing_state.h>
#include <ioj/sim/player/phase_inputs.h>
#include <ioj/sim/player/physical_movement_state.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/sim/player/player_flight_intent.h>
#include <ioj/sim/player/player_presentation_state.h>
#include <ioj/sim/player/player_sim_config.h>
#include <ioj/sim/player/player_simulation_state.h>
#include <ioj/sim/player/ship_laser_mode.h>
#include <ioj/sim/player/space_ship_common.h>
#include <ioj/sim/player/trigger_mode.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/transform3f.h>
#include <ioj/vector_value_math.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct LevelSim;
class EntityLedger;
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

    auto physical_state() const noexcept -> PhysicalMovementState const& { return state_.physical; }
    auto controller_state() const noexcept -> FlightControllerState const& {
        return state_.controller;
    }

    auto presentation_state() const noexcept -> PlayerPresentationState const& {
        return state_.presentation;
    }

    auto flight_intent() const noexcept -> PlayerFlightIntent const& { return flight_intent_; }
    auto target_speed() const noexcept -> float;

    /* **************************************** */
    // Weapons
    /* **************************************** */
    void upgrade_laser() noexcept;
    void select_next_laser_trigger_mode() noexcept;
    void select_previous_laser_trigger_mode() noexcept;
    void set_laser_trigger_mode(ShipTriggerMode value) noexcept;

    /* **************************************** */
    // Health and status
    /* **************************************** */
    void add_health(Health delta);
    [[nodiscard]] auto health(HealthTable const& health_table) const -> ShipHealth;
    [[nodiscard]] auto is_alive(HealthTable const& health_table) const -> bool;

    auto speed() const noexcept -> float;
    auto energy() const -> float;
    auto get_middle_socket() const -> Transform3f;
    auto laser_effective_range() const noexcept -> float;

    /* **************************************** */
    // Sim state
    /* **************************************** */
    EntityId unique_entity_id;
    Team team{Team::White};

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
    ShipTriggerMode laser_trigger_mode{ShipTriggerMode::Burst3};

  private:
    /* **************************************** */
    // Tick phases
    /* **************************************** */
    void initialise(PlayerSpawnData const& spawn,
                    EntityTables& tables,
                    EntityLedger& ledger,
                    SimClock const& clock,
                    float missile_cooldown);
    void update_entity_lookup_table(EntityTables& tables, [[maybe_unused]] SimClock const& clock);
    void prepare_tick(float dt, EntityTables& tables, SimClock const& clock);
    void think(float dt, PlayerEvents& events);
    void apply_movement(ActionInputs const inputs);
    void generate_fire_commands();
    void resolve_damage_events(ResolutionInputs const inputs);

    /* **************************************** */
    // Movement
    /* **************************************** */
    void reset_speed_responses(PlayerSimulationState& state) const noexcept;
    void update_movement(float dt, PlayerSimulationState& state) const noexcept;
    void update_body_orientation(float dt, PlayerSimulationState& state);
    void update_boost_brake(float dt, PlayerSimulationState& state, PlayerEvents& events);
    void update_propulsion_action(PlayerSimulationState& state, PlayerEvents& events);

    /* **************************************** */
    // Weapons
    /* **************************************** */
    void set_laser_mode(LaserFiringState mode) noexcept;
    void update_laser_firing();
    void fire_laser();
    void materialize_fire_command(ActionInputs const inputs);
    void fire_lasers_from(ActionInputs const inputs, std::span<Transform3f const> fire_points);

    /* **************************************** */
    // Health
    /* **************************************** */
    void apply_inputs(PlayerSimulationState& state, PlayerEvents& events);

    /* **************************************** */
    // Dependencies and internal state
    /* **************************************** */
    friend class InitialisationInterface;
    friend class PreparationInterface;
    friend class ThinkingInterface;
    friend class ActionInterface;
    friend class ResolutionInterface;
    friend struct sim::LevelSim;

    PlayerSimulationState state_{};
    PlayerSimulationState planned_state_{};
    PlayerFlightIntent flight_intent_{};
    bool fire_requested_{};
    enum class SecondaryFire { Idle, Requested };
    SecondaryFire secondary_fire_{};
    PlayerSimConfig config_{};
    Health max_health_{1000};
    PlayerInputEvents input_queue_;
    std::pmr::vector<Health> health_changes_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace ioj::sim::player
