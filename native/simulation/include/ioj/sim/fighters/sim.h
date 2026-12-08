#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/fighters/fighter_navigation.h>
#include <ioj/sim/fighters/fighter_navigation_scratch.h>
#include <ioj/sim/fighters/fighter_spawn_queue.h>
#include <ioj/sim/fighters/phase_inputs.h>
#include <ioj/sim/fighters/runtime_config.h>
#include <ioj/sim/tasks/task_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
class EntityLookupTables;
class LevelSpawnManager;
struct LevelSim;
}

namespace ioj::sim::fighters {
class InitialisationInterface;
class PreparationInterface;
class ThinkingInterface;
class ActionInterface;
class ResolutionInterface;
class ResolutionCommitInterface;

// Simulate fighter behaviour across tick phases.
struct Sim {
    using EntityStorage = FighterEntityData;

    Sim(EntityTables& tables, std::pmr::memory_resource& memory)
        : tables_{tables}
        , entities_{memory} {}
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto entities() const -> EntityStorage::CompactConstView { return entities_.const_view(); }
    auto num_instances() const noexcept -> std::uint32_t;

  private:
    using NavigationScratch = fighters::NavigationScratch;
    using NavigationRiskTier = fighters::NavigationRiskTier;

    static constexpr std::uint32_t n_avoidance_choices_{avoidance_direction_count};
    static constexpr std::uint8_t clear_scans_to_end_avoidance_{2};
    static constexpr std::uint8_t lower_risk_scans_to_demote_{2};
    static constexpr std::uint32_t max_separation_neighbours_{separation_neighbour_limit};

    /* **************************************** */
    // Sim phases
    /* **************************************** */
    void initialise(FighterSimConfig const& new_config, SimClock const& clock);
    void update_entity_lookup_table(EntityTables& entity_tables, SimClock const& clock);
    void prepare_tick(PreparationInputs inputs);
    void think(ThinkingInputs const inputs);
    void plan_instructions(ThinkingInputs inputs);
    void change_task(std::uint32_t row, tasks::TaskId task, ThinkingInputs inputs);
    void clear_task_intent(std::uint32_t row);
    void plan_attack_positions();
    void plan_movement(ThinkingInputs const inputs);
    void apply_movement(ActionInputs const inputs);
    void generate_fire_commands(ThinkingInputs const inputs);
    void resolve_damage_events(ResolutionInputs const inputs);
    void remove_entities(ResolutionCommitInputs inputs);
    void finish_action();

    /* **************************************** */
    // Movement
    /* **************************************** */
    void update_velocities(EntityStorage::CompactView fighters, float dt);
    void rotate(EntityStorage::CompactView fighters, float dt);
    void update_navigation_steering(ThinkingInputs const inputs);
    void collect_navigation_updates(NavigationScratch& scratch);
    void update_separation_observations(NavigationScratch& scratch, ThinkingInputs const inputs);
    void apply_separation_steering();
    void scan_preferred_navigation(NavigationScratch& scratch,
                                   float clearance,
                                   float scan_distance,
                                   ThinkingInputs const inputs);
    void scan_alternative_navigation(NavigationScratch& scratch,
                                     float clearance,
                                     float scan_distance,
                                     ThinkingInputs const inputs);
    void execute_navigation_sweeps(NavigationScratch& scratch,
                                   float clearance,
                                   ThinkingInputs const inputs);
    void select_navigation_alternatives(NavigationScratch& scratch, float safe_progress_distance);
    void apply_navigation_choices(NavigationScratch& scratch);

    /* **************************************** */
    // Combat
    /* **************************************** */
    void handle_firing(EntityStorage::CompactView data, ThinkingInputs const inputs);
    void emit_lasers(EntityStorage::CompactView data, ActionInputs inputs);

    /* **************************************** */
    // Spawning
    /* **************************************** */
    auto spawn(FighterSpawnQueue::CompactConstView spawns, PreparationInputs inputs)
        -> std::span<EntityId const>;

    /* **************************************** */
    // Destruction
    /* **************************************** */
    void remove_dead_entities(std::span<std::uint32_t const> local_indices_to_remove,
                              EntityLookupTables& lookups);

    /* **************************************** */
    // Targets
    /* **************************************** */
    void refresh_target_data(ThinkingInputs const inputs);

    friend class sim::LevelSpawnManager;
    friend class InitialisationInterface;
    friend class PreparationInterface;
    friend class ThinkingInterface;
    friend class ActionInterface;
    friend class ResolutionInterface;
    friend class ResolutionCommitInterface;

    RuntimeConfig config_{};
    TeamCounts live_carrier_fighters_{};
    std::int16_t attack_cleaner_{};
    EntityTables& tables_;
    EntityStorage entities_{};
};
} // namespace ioj::sim::fighters
