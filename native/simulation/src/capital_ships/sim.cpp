#include "ioj/sim/capital_ships/sim.h"

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/sim_clock.h>

#include <cassert>
#include <cstdint>
#include <span>

namespace ioj::sim::capital_ships {

/* **************************************** */
// Configuration
/* **************************************** */
// Level initialisation
void Sim::initialise(settings::PositiveHealth const max_health) {
    max_health_ = max_health;
    profiling::plot("Sandbox/CapitalShipCount", 0);
}

/* **************************************** */
// Sim phases
/* **************************************** */
// Resolution
void Sim::resolve_damage_events(ResolutionInputs const inputs) {

    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::resolve_damage_events");
    auto const healths{inputs.tables.health_view(EntityType::CapitalShip)};
    sim::resolve_damage_events(inputs.damage_queue.events_for(EntityType::CapitalShip),
                               inputs.tables,
                               healths,
                               inputs.local_indices_to_remove,
                               inputs.entity_death_info);
}

// ResolutionCommit
void Sim::remove_entities(ResolutionCommitInputs const inputs) {
    assert(is_removal_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::remove_entities");
    sort_removal_indices(inputs.local_indices_to_remove);

    handle_dead_entities(inputs);
}
void Sim::finish_action() {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::finish_action");
    profiling::plot("Sandbox/CapitalShipCount", num_instances());
}

/* **************************************** */
// Accessors
/* **************************************** */
auto Sim::num_instances() const noexcept -> std::uint32_t {
    return entities_.num();
}

/* **************************************** */
// Ship spawning
/* **************************************** */
auto Sim::register_ships(LevelCapitalSpawnEvents::CompactConstView const spawn_data,
                         SpawnContext const context,
                         EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::register_ships");
    auto const n_to_add{spawn_data.num()};
    if (n_to_add == 0) {
        return {};
    }

    auto const first_new_index{entities_.num()};
    assert(is_preparation_mutation_allowed(context.clock));
    spawn_data.validate();
    entities_.add_uninitialised(n_to_add);

    auto const spawn_teams{spawn_data.teams()};
    auto const spawn_healths{spawn_data.healths()};
    auto const new_entity_ids{entities_.right(n_to_add).entity_ids()};
    context.ledger.record_spawns(
        EntityType::CapitalShip, spawn_teams, spawn_healths, new_entity_ids);
    auto& shared{context.tables.shared};
    auto const added{shared.insert_capital_ships(new_entity_ids, entities_)};
    auto const fixed{added.fixed.view_orientations().resolve()};
    auto const stationary{added.stationary.view_locations().resolve()};
    auto const shared_teams{added.teams.teams()};
    EntityTables::initialise_health(
        added.health.healths(), spawn_healths, shared.capital_ship_lookup.view().capitals());
    auto const locations{spawn_data.view_locations().resolve()};
    auto const rotations{spawn_data.view_rotations().resolve()};
    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const index{first_new_index + i};
        shared_teams[i] = spawn_teams[i];
        stationary.set(i, locations[i]);
        fixed.set(i, rotations[i]);
        changes.add(EntityFrameChangeKind::Spawn,
                    index,
                    locations[i],
                    rotations[i],
                    spawn_teams[i],
                    new_entity_ids[i]);
    }
    return new_entity_ids;
}

/* **************************************** */
// Death handling
/* **************************************** */
void Sim::handle_dead_entities(ResolutionCommitInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::handle_dead_entities");
    if (inputs.local_indices_to_remove.empty()) {
        return;
    }

    auto const entities{entities_.const_view()};
    auto const entity_ids{entities.entity_ids()};

    for (auto const index : inputs.local_indices_to_remove) {
        inputs.changes.add(EntityFrameChangeKind::RemoveSwap,
                           index,
                           Vector3f{},
                           Quaternion4f{},
                           Team{},
                           entity_ids[index]);
    }

    inputs.tables.shared.retire_capital_ships(
        entities_, inputs.local_indices_to_remove, inputs.scratch);
}

} // namespace capital_ships
