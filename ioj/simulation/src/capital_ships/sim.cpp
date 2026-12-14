#include "ioj/sim/capital_ships/sim.h"

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>

#include <algorithm>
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
    sim::resolve_damage_events(inputs.damage_queue.events_for(EntityType::CapitalShip),
                               inputs.tables,
                               inputs.removals,
                               inputs.entity_death_info);
}

// ResolutionCommit
void Sim::remove_entities(ResolutionCommitInputs const inputs) {
    assert(is_removal_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::remove_entities");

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
auto Sim::register_ships(LevelCapitalSpawnEvents::CompactConstView const requested,
                         SpawnContext const context,
                         EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::register_ships");
    auto const available{context.tables.available(EntityType::CapitalShip, context.ledger)};
    auto const n_to_add{std::min(requested.num(), available)};
    auto const spawn_data{requested.slice(0, n_to_add)};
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
    context.ledger.record_spawns(context.tables.teams(),
                                 EntityType::CapitalShip,
                                 spawn_teams,
                                 spawn_healths,
                                 new_entity_ids);
    context.tables.append(EntityType::CapitalShip, new_entity_ids.front().index(), n_to_add);
    local_rows_.append(new_entity_ids, first_new_index);

    auto const healths{
        context.tables.healths().subspan(team_agent_index(new_entity_ids.front()), n_to_add)};
    auto const fixed{
        context.tables.orientations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const stationary{
        context.tables.locations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const locations{spawn_data.view_locations().resolve()};
    auto const rotations{spawn_data.view_rotations().resolve()};
    for (std::uint32_t i{}; i < n_to_add; ++i) {
        healths[i] = spawn_healths[i];
        stationary.set(i, locations[i]);
        fixed.set(i, rotations[i]);
        changes.add(EntityFrameChangeKind::Spawn,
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
    if (inputs.removals.empty()) {
        return;
    }

    for (auto const id : inputs.removals) {
        inputs.changes.add(EntityFrameChangeKind::Remove, Vector3f{}, Quaternion4f{}, Team{}, id);
    }
    inputs.tables.remove(inputs.removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : inputs.removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.num() - 1])};
        entities_.remove_at_swap(row, 1);
    }
}

} // namespace capital_ships
