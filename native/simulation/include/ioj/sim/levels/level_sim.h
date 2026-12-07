#pragma once
#include <ioj/column_math.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/beams/power_collision.h>
#include <ioj/sim/beams/sim.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/expressions/timer_ticks.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/levels/level_memory_manager.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_spawn_manager.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/tick_player_ship_state.h>
#include <ioj/sim/ordnance/platforms.h>
#include <ioj/sim/ordnance/sim.h>
#include <ioj/sim/overlap_handler.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/repair_craft/sim.h>
#include <ioj/sim/spinners/sim.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/sim/turrets/sim.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <vector>

namespace ioj::sim {

struct LevelSimTestAccess;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// Run level systems in tick-phase order.
struct LevelSim {
    using tick_type = SimClock::tick_type;
    using time_type = SimClock::time_type;

    /* **************************************** */
    // Construction and lifecycle
    /* **************************************** */
    explicit LevelSim(LevelSimInitData data,
                      std::pmr::memory_resource& memory,
                      std::optional<LevelResult>* tick_zero_end_result = nullptr);

    LevelSim(LevelSim const&) = delete;
    LevelSim(LevelSim&&) = delete;

    auto operator=(LevelSim const&) -> LevelSim& = delete;
    auto operator=(LevelSim&&) -> LevelSim& = delete;

    void start();
    void pause();
    void resume();

    /* **************************************** */
    // Simulation
    /* **************************************** */
    // Only the transition to Stopped produces a result.
    auto advance(time_type dt) -> std::optional<LevelResult>;
    auto read_access() const -> LevelReadAccess { return LevelReadAccess{*this}; }

    /* **************************************** */
    // Configuration and commands
    /* **************************************** */
    void add_player_health(Health delta) {
        auto& player{player_ship_simulation_.value()};
        if (player.is_alive(entity_tables_.health)) {
            player.add_health(delta);
        }
    }

    void append_player_input(player::PlayerInputFrame input) {
        if (player_ship_simulation_) {
            player_ship_simulation_->input_queue_.append_frame(input);
        }
    }

    /* **************************************** */
    // Level results
    /* **************************************** */
    auto stop_run(RunEndReason reason) -> std::optional<LevelResult>;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto state() const noexcept -> LevelState { return state_; }
    auto requested_state() const -> LevelState;
    auto points(Team team) const noexcept -> TeamPoints { return points_[team]; }
    auto clock() const noexcept -> SimClock const& { return clock_; }
    auto player_ship_simulation() const -> player::Sim const* {
        return player_ship_simulation_.has_value() ? &player_ship_simulation_.value() : nullptr;
    }

    auto lasers() const -> lasers::Sim const& { return lasers_simulation_; }
    auto capital_ships() const -> capital_ships::Sim const& { return capital_ships_simulation_; }
    auto fighters() const -> fighters::Sim const& { return fighters_simulation_; }
    auto repair_craft() const -> repair_craft::Sim const& { return repair_craft_simulation_; }
    auto turrets() const -> turrets::Sim const& { return turrets_simulation_; }
    auto spinners() const -> spinners::Sim const& { return spinners_simulation_; }
    auto entity_ledger() const -> EntityLedger const& { return entity_ledger_; }
    auto entity_tables() const -> EntityTables const& { return entity_tables_; }
    auto conditions() const -> ConditionManager const& { return conditions_; }
    auto conditions() -> ConditionManager& { return conditions_; }
    auto events() -> LevelEventManager& { return event_manager_; }
    auto events() const -> LevelEventManager const& { return event_manager_; }
    auto task_manager() const -> tasks::TaskManager const& { return task_manager_; }
    auto run_ticks_remaining() const -> std::optional<TimerTicks> {
        return timers_.run_ticks_remaining();
    }
    auto level_metadata() const -> levels::LevelMetadata const& { return level_metadata_; }
    auto spatial_query_manager() const -> SpatialQueryManager const& { return spatial_queries_; }
    auto memory_manager() const noexcept -> LevelMemoryManager const& { return memory_manager_; }
  private:
    void refresh_spatial_index();
    friend struct LevelSimTestAccess;
    friend class LevelReadAccess;

    /* **************************************** */
    // Subsystem setup
    /* **************************************** */
    auto level_spawn_context() -> LevelSpawnContext;
    void initialise_subsystems(LevelSimInitData const& data);

    /* **************************************** */
    // Tick phases
    /* **************************************** */
    template <TickPlayerShipState PlayerState>
    void advance_tick(float tick_period);

    void collect_spawn_candidates(EntityTypeSizes const& previous_issued_counts);
    void
        track_player_movement(EntityId player, Transform3d const& before, Transform3d const& after);
    void detect_and_handle_overlaps(FrameMemoryResource& scratch);

    LevelState state_{LevelState::Uninitialised};
    TeamArray<TeamPoints> points_{};
    SimClock clock_;

    LevelMemoryManager memory_manager_;
    SimulationFrameEvents frame_events_{memory_manager_.level_memory()};
    EntityLedger entity_ledger_{memory_manager_.level_memory()};
    DamageQueue damage_queue_{memory_manager_.level_memory()};
    EntityTables entity_tables_{memory_manager_.level_memory()};
    InfrastructureEntities infrastructure_;
    TeamRelationships relationships_;
    Economy economy_;
    beams::PowerCollision power_collision_;
    ordnance::Sim ordnance_;
    ordnance::MissilePlatforms missile_platforms_;
    SpatialQueryManager spatial_queries_{memory_manager_.level_memory()};
    OverlapHandler overlap_handler_;
    std::pmr::vector<EntityId> overlap_candidates_;

    lasers::Sim lasers_simulation_{memory_manager_.level_memory()};
    beams::Sim beams_{memory_manager_.level_memory()};
    std::optional<player::Sim> player_ship_simulation_;
    fighters::Sim fighters_simulation_{entity_tables_, memory_manager_.level_memory()};
    repair_craft::Sim repair_craft_simulation_;
    capital_ships::Sim capital_ships_simulation_{memory_manager_.level_memory()};
    turrets::Sim turrets_simulation_{memory_manager_.level_memory()};
    spinners::Sim spinners_simulation_{entity_tables_, memory_manager_.level_memory()};

    tasks::TaskManager task_manager_;
    ConditionManager conditions_;
    Timers timers_;
    levels::LevelMetadata level_metadata_;
    LevelEventManager event_manager_;
    LevelSpawnManager spawn_manager_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace ioj::sim
