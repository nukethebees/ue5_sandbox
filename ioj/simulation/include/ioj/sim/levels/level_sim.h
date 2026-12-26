#pragma once
#include <ioj/enum_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/memory/scratch_memory.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/expressions/timer_ticks.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/levels/level_memory_manager.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_spawn_manager.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/mines/mines.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/sim/player/sim.h>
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
                      std::optional<LevelResult>& tick_zero_end_result);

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
        if (player.is_alive(entity_tables_)) {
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
    auto missiles() const -> MissileEntities const& { return missiles_.entities(); }
    auto mine_ids() const { return mines_.entity_ids(); }
    auto capital_ships() const -> capital_ships::Sim const& { return capital_ships_simulation_; }
    auto fighters() const -> fighters::Sim const& { return fighters_simulation_; }
    auto turrets() const -> turrets::Sim const& { return turrets_simulation_; }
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
  private:
    using Removals = EnumArray<std::pmr::vector<EntityId>, EntityType>;

    friend LevelReadAccess;

    /* **************************************** */
    // Subsystem setup
    /* **************************************** */
    LevelSim(LevelSimInitData&& data,
             std::pmr::memory_resource& memory,
             std::optional<LevelResult>& tick_zero_end_result,
             std::uint32_t worker_count);

    auto level_spawn_context() -> LevelSpawnContext;
    void initialise_subsystems(LevelSimInitData const& data);

    /* **************************************** */
    // Tick phases
    /* **************************************** */
    void advance_tick(float tick_period);
    void resolve_damage(player::Sim* ship, Removals& removals);

    void detect_and_handle_overlaps(FrameMemoryResource& scratch);

    LevelState state_{LevelState::Uninitialised};
    TeamArray<TeamPoints> points_{};
    SimClock clock_;

    LevelMemoryManager memory_manager_;
    memory::ScratchMemory tick_scratch_;
    memory::ScratchMemory phase_scratch_;
    SimulationFrameEvents frame_events_;
    EntityLedger entity_ledger_;
    DamageQueue damage_queue_;
    ExplosionSystem explosions_;
    Missiles missiles_;
    Mines mines_;
    EntityTables entity_tables_;
    SpatialQueryManager spatial_queries_;
    Health::value_type damage_per_overlap_detection_;

    lasers::Sim lasers_simulation_;
    std::optional<player::Sim> player_ship_simulation_;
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
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace ioj::sim
