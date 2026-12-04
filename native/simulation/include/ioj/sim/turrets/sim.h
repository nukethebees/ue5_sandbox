#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_spawn_tables.h>
#include <ioj/sim/turrets/beam_segment.h>
#include <ioj/sim/turrets/phase_inputs.h>
#include <ioj/sim/turrets/turret_entity_data.h>
#include <ioj/sim/turrets/turret_sim_config.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct SpawnContext;
struct SimClock;
class LevelSpawnManager;
}

namespace ioj::sim::turrets {
class InitialisationInterface;
class PreparationInterface;
class ThinkingInterface;
class ResolutionInterface;
class ResolutionCommitInterface;
class SpawnInterface;

// Simulate turret targeting. Schedule weapon fire.
struct Sim {
    using EntityStorage = TurretEntityData;

    explicit Sim(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : entities_{memory}
        , beam_segments_{&memory} {}
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    /* **************************************** */
    // Configuration
    /* **************************************** */
    auto get_entities() const -> EntityStorage::CompactConstView { return entities_.const_view(); }

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto num_instances() const noexcept -> std::uint32_t;
    auto beam_segments() const noexcept -> std::span<BeamSegment const> { return beam_segments_; }

  private:
    /* **************************************** */
    // Sim phases
    /* **************************************** */
    void initialise(TurretSimConfig const& new_config);
    void update_entity_lookup_table(EntityTables& tables, SimClock const& clock);
    void prepare_tick(EntityTables& tables, SimClock const& clock);
    void think(ThinkingInputs const inputs);
    void generate_fire_commands(ThinkingInputs const inputs);
    void resolve_damage_events(ResolutionInputs const inputs);
    void remove_entities(ResolutionCommitInputs const inputs);
    void finish_action();

    /* **************************************** */
    // Spawning
    /* **************************************** */
    auto register_turrets(LevelTurretSpawnEvents::CompactConstView const spawn_data,
                          SpawnContext context,
                          EntityFrameChanges& changes) -> std::span<EntityId const>;

    /* **************************************** */
    // Searching
    /* **************************************** */
    void perform_search(ThinkingInputs const inputs);
    void refresh_target_data(ThinkingInputs const inputs);
    void perform_search_on_slice(std::uint32_t begin,
                                 std::uint32_t end,
                                 float radius,
                                 ThinkingInputs const inputs);

    /* **************************************** */
    // Attacking
    /* **************************************** */
    void fire_projectiles(ThinkingInputs inputs, std::span<std::uint32_t const> rows);
    void fire_beams(ThinkingInputs inputs, std::span<std::uint32_t const> rows);
    auto disengage_radius() const -> float;

    /* **************************************** */
    // Death handling
    /* **************************************** */
    void handle_dead_entities(ResolutionCommitInputs const inputs);

    friend class InitialisationInterface;
    friend class PreparationInterface;
    friend class ThinkingInterface;
    friend class ResolutionInterface;
    friend class ResolutionCommitInterface;
    friend class SpawnInterface;

    TurretSimConfig config_{};

    EntityStorage entities_{};
    std::pmr::vector<BeamSegment> beam_segments_;
    std::int32_t target_refresh_next_offset_{0};
};
} // namespace ioj::sim::turrets
