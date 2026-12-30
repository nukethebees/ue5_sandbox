#pragma once
#include <ioj/memory/memory_resource.h>
#include <ioj/memory/scratch_memory.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/expressions/timer_ticks.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/health_manager.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_spawn_manager.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/levels/simulation_frame_events.h>
#include <ioj/sim/mines/mines.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/sim/player/player_input_frame.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/sim/turrets/sim.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>

namespace ioj::sim {

// Run level systems in tick-phase order.
struct LevelSim {
    using tick_type = SimClock::tick_type;
    using time_type = SimClock::time_type;

    /* **************************************** */
    // Construction and lifecycle
    /* **************************************** */
    explicit LevelSim(LevelSimInitData data,
                      std::pmr::memory_resource& memory,
                      std::optional<LevelResult>& tick_zero_end_result);

    LevelSim(LevelSim const&) = delete;
    LevelSim(LevelSim&&) = delete;

    auto operator=(LevelSim const&) -> LevelSim& = delete;
    auto operator=(LevelSim&&) -> LevelSim& = delete;

    void start() noexcept;
    void pause() noexcept;
    void resume() noexcept;
    void queue_level_end(TimerTicks delay);

    /* **************************************** */
    // Simulation
    /* **************************************** */
    // Only the transition to Stopped produces a result.
    auto advance(time_type dt) -> std::optional<LevelResult>;

    /* **************************************** */
    // Configuration and commands
    /* **************************************** */
    void append_player_input(player::PlayerInputFrame input) noexcept {
        if (player_ship_simulation_.is_alive(entity_tables_)) {
            input_queue_.append_frame(input);
        }
    }

    /* **************************************** */
    // Level results
    /* **************************************** */
    auto stop_run(RunOutcome outcome) -> std::optional<LevelResult>;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto state() const noexcept -> LevelState { return state_; }
    auto requested_state() const noexcept -> LevelState;
    auto points(Team team) const noexcept -> TeamPoints { return points_[team]; }
    auto clock() const noexcept -> SimClock const& { return clock_; }

    // Borrowed column pointers and projections expire on advance or state mutation.
    auto frame_events() const noexcept -> SimulationFrameEvents const& { return frame_events_; }
    auto player_ship_simulation() const noexcept -> player::Sim const* {
        return player_ship_simulation_.entity_id().is_valid() ? &player_ship_simulation_ : nullptr;
    }

    auto lasers() const noexcept -> lasers::Sim const& { return lasers_simulation_; }
    auto missiles() const noexcept -> MissileEntities const& { return missiles_.entities(); }
    auto mine_ids() const noexcept { return mines_.entity_ids(); }
    auto capital_ships() const noexcept -> capital_ships::Sim const& {
        return capital_ships_simulation_;
    }
    auto fighters() const noexcept -> fighters::Sim const& { return fighters_simulation_; }
    auto turrets() const noexcept -> turrets::Sim const& { return turrets_simulation_; }
    auto entity_ledger() const noexcept -> EntityLedger const& { return entity_ledger_; }
    auto entity_tables() const noexcept -> EntityTables const& { return entity_tables_; }
    auto conditions() const noexcept -> ConditionManager const& { return conditions_; }
    auto conditions() noexcept -> ConditionManager& { return conditions_; }
    auto events() noexcept -> LevelEventManager& { return event_manager_; }
    auto events() const noexcept -> LevelEventManager const& { return event_manager_; }
    auto task_manager() const noexcept -> tasks::TaskManager const& { return task_manager_; }
    auto level_metadata() const noexcept -> levels::LevelMetadata const& { return level_metadata_; }
    auto spatial_query_manager() const noexcept -> SpatialQueryManager const& {
        return spatial_queries_;
    }
  private:
    /* **************************************** */
    // Subsystem setup
    /* **************************************** */
    LevelSim(LevelSimInitData&& data,
             std::pmr::memory_resource& memory,
             std::optional<LevelResult>& tick_zero_end_result,
             std::uint32_t worker_count);

    auto level_spawn_context() noexcept -> LevelSpawnContext;
    void initialise_subsystems(LevelSimInitData const& data);

    /* **************************************** */
    // Tick phases
    /* **************************************** */
    void advance_tick(float tick_period);
    void detect_and_handle_overlaps(memory::MemoryResource& scratch);

    LevelState state_{LevelState::Uninitialised};
    TeamArray<TeamPoints> points_{};
    SimClock clock_;

    memory::ScratchMemory tick_scratch_;
    memory::ScratchMemory phase_scratch_;
    SimulationFrameEvents frame_events_;
    EntityLedger entity_ledger_;
    HealthManager health_manager_;
    ExplosionSystem explosions_;
    Missiles missiles_;
    Mines mines_;
    EntityTables entity_tables_;
    SpatialQueryManager spatial_queries_;
    Health::value_type damage_per_overlap_detection_;

    lasers::Sim lasers_simulation_;
    player::Sim player_ship_simulation_;
    player::PlayerInputEvents input_queue_;
    fighters::Sim fighters_simulation_;
    capital_ships::Sim capital_ships_simulation_;
    turrets::Sim turrets_simulation_;

    tasks::TaskManager task_manager_;
    ConditionManager conditions_;
    Timers timers_;
    levels::LevelMetadata level_metadata_;
    LevelEventManager event_manager_;
    LevelSpawnManager spawn_manager_;
};
} // namespace ioj::sim
