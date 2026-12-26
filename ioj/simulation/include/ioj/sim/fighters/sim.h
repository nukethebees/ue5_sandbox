#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/entities/entity_row_lookup.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/fighters/fighter_navigation.h>
#include <ioj/sim/fighters/fighter_navigation_scratch.h>
#include <ioj/sim/fighters/fighter_spawn_queue.h>
#include <ioj/sim/fighters/phase_inputs.h>
#include <ioj/sim/fighters/runtime_config.h>
#include <ioj/sim/tasks/task_id.h>
#include <ioj/vectors3f.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct EntityTables;
class LevelSpawnManager;
struct LevelSim;
}

namespace ioj::sim::fighters {
class InitialisationInterface;
class PreparationInterface;
class ThinkingInterface;
class ActionInterface;
class ResolutionCommitInterface;

// Simulate fighter behaviour across tick phases.
struct Sim {
    using EntityStorage = FighterEntityData;

    Sim(std::pmr::memory_resource& memory, std::uint32_t limit)
        : entities_{limit}
        , local_rows_{memory} {}
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto entities() const -> EntityStorage::View<true> { return entities_.view(); }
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
    void initialise(FighterSimConfig const& new_config,
                    float fire_point_distance,
                    SimClock const& clock);
    void prepare_tick();
    void think(ThinkingInputs inputs);
    void plan_instructions(ThinkingInputs inputs);
    void change_task(std::uint32_t row, tasks::TaskId task, ThinkingInputs inputs);
    void clear_task_intent(std::uint32_t row, Vectors3f::View<true> locations);
    void plan_attack_positions(Vectors3f::View<true> locations);
    void plan_movement(ThinkingInputs inputs);
    void emit_fire_commands(ActionInputs inputs);
    void generate_fire_commands(ThinkingInputs inputs);
    void remove_entities(ResolutionCommitInputs inputs);
    void finish_action();

    /* **************************************** */
    // Movement
    /* **************************************** */
    void update_navigation_steering(ThinkingInputs inputs);
    void collect_navigation_updates(NavigationScratch& scratch);
    void update_separation_observations(NavigationScratch& scratch, ThinkingInputs inputs);
    void apply_separation_steering();
    void scan_preferred_navigation(NavigationScratch& scratch,
                                   float clearance,
                                   float scan_distance,
                                   ThinkingInputs inputs);
    void scan_alternative_navigation(NavigationScratch& scratch,
                                     float clearance,
                                     float scan_distance,
                                     ThinkingInputs inputs);
    void execute_navigation_sweeps(NavigationScratch& scratch,
                                   std::uint32_t trace_count,
                                   float clearance,
                                   ThinkingInputs inputs);
    void select_navigation_alternatives(NavigationScratch& scratch,
                                        float safe_progress_distance,
                                        Vectors3f::View<true> locations);
    void apply_navigation_choices(NavigationScratch& scratch);

    /* **************************************** */
    // Combat
    /* **************************************** */
    void handle_firing(EntityStorage::View<false> data, ThinkingInputs inputs);

    /* **************************************** */
    // Spawning
    /* **************************************** */
    auto spawn(FighterSpawnQueue const& spawns,
               std::uint32_t first,
               std::uint32_t count,
               PreparationInputs inputs) -> std::span<EntityId const>;

    /* **************************************** */
    // Destruction
    /* **************************************** */
    void remove_dead_entities(ResolutionCommitInputs inputs);

    /* **************************************** */
    // Targets
    /* **************************************** */
    void refresh_target_data(ThinkingInputs inputs);

    friend sim::LevelSpawnManager, InitialisationInterface, PreparationInterface, ThinkingInterface,
        ActionInterface, ResolutionCommitInterface;

    RuntimeConfig config_{};
    TeamCounts live_carrier_fighters_{};
    std::int16_t attack_cleaner_{};
    EntityStorage entities_;
    EntityRowLookup local_rows_;
};
} // namespace ioj::sim::fighters
