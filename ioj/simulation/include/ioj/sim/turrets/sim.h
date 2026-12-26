#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_row_lookup.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_spawn_tables.h>
#include <ioj/sim/turrets/phase_inputs.h>
#include <ioj/sim/turrets/turret_entity_data.h>
#include <ioj/sim/turrets/turret_sim_config.h>

#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct SpawnContext;
struct SimClock;
class LevelSpawnManager;
}

namespace ioj::sim::turrets {
class InitialisationInterface;
class PreparationInterface;
class ThinkingInterface;
class ResolutionCommitInterface;
class SpawnInterface;

// Simulate turret targeting. Schedule weapon fire.
struct Sim {
    using EntityStorage = TurretEntityData;

    Sim(std::pmr::memory_resource& memory, std::uint32_t limit)
        : entities_{limit}
        , local_rows_{memory} {}
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    /* **************************************** */
    // Configuration
    /* **************************************** */
    auto get_entities() const -> EntityStorage const& { return entities_; }

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto num_instances() const noexcept -> std::uint32_t;

  private:
    /* **************************************** */
    // Sim phases
    /* **************************************** */
    void initialise(TurretSimConfig const& new_config,
                    Vector3f fire_point_offset,
                    SimClock const& clock);
    void prepare_tick();
    void think(ThinkingInputs inputs);
    void generate_fire_commands(ThinkingInputs inputs);
    void remove_entities(ResolutionCommitInputs inputs);
    void finish_action();

    /* **************************************** */
    // Spawning
    /* **************************************** */
    auto register_turrets(LevelTurretSpawnEvents const& spawn_data,
                          std::uint32_t first,
                          std::uint32_t count,
                          SpawnContext context,
                          EntityFrameChanges& changes) -> std::span<EntityId const>;

    /* **************************************** */
    // Searching
    /* **************************************** */
    void perform_search(EntityTables const& tables, SpatialQueryManager const& spatial_queries);
    void refresh_target_data(ThinkingInputs inputs);
    void perform_search_on_slice(std::uint32_t begin,
                                 std::uint32_t end,
                                 float radius,
                                 EntityTables const& tables,
                                 SpatialQueryManager const& spatial_queries);

    /* **************************************** */
    // Attacking
    /* **************************************** */
    void fire_at_enemies(ThinkingInputs inputs);
    auto disengage_radius() const -> float;

    /* **************************************** */
    // Death handling
    /* **************************************** */
    void handle_dead_entities(ResolutionCommitInputs inputs);

    friend InitialisationInterface, PreparationInterface, ThinkingInterface,
        ResolutionCommitInterface, SpawnInterface;

    TurretSimConfig config_{};
    Vector3f fire_point_offset_{};

    EntityStorage entities_;
    EntityRowLookup local_rows_;
    std::int32_t target_refresh_next_offset_{0};
    NonNegative<std::int16_t> cooldown_restart_ticks_{};
    std::int16_t cooldown_cleaner_{};
};
} // namespace ioj::sim::turrets
