#pragma once
#include <ioj/levels/team.h>
#include <ioj/settings/simulation_constraints.h>
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/capital_ships/phase_inputs.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_row_lookup.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_spawn_tables.h>

#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct SpawnContext;
class LevelSpawnManager;
}

namespace ioj::sim::capital_ships {
class InitialisationInterface;
class ResolutionCommitInterface;
class SpawnInterface;

// Simulate capital ship lifecycles.
struct Sim {
    using EntityStorage = CapitalEntityData;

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
    auto get_entities() const -> EntityStorage::View<true> { return entities_.view(); }

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto num_instances() const noexcept -> std::uint32_t;

  private:
    /* **************************************** */
    // Sim phases
    /* **************************************** */
    void initialise(settings::PositiveHealth max_health);
    void remove_entities(ResolutionCommitInputs inputs);
    void finish_action();

    /* **************************************** */
    // Ship spawning
    /* **************************************** */
    auto register_ships(LevelCapitalSpawnEvents const& spawn_data,
                        std::uint32_t first,
                        std::uint32_t count,
                        SpawnContext context,
                        EntityFrameChanges& changes) -> std::span<EntityId const>;

    /* **************************************** */
    // Death handling
    /* **************************************** */
    void handle_dead_entities(ResolutionCommitInputs inputs);

    friend InitialisationInterface, ResolutionCommitInterface, SpawnInterface;

    settings::PositiveHealth max_health_{Health{5000}};

    EntityStorage entities_;
    EntityRowLookup local_rows_;
};
} // namespace ioj::sim::capital_ships
