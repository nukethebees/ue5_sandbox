#include "ioj/sim/capital_ships/sim.h"

#include <ioj/column_math.h>
#include <ioj/require.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_ledger.h>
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
    auto const new_entity_ids{entities_.right(n_to_add).entity_ids()};
    context.ledger.record_spawns(
        context.tables.teams(), EntityType::CapitalShip, spawn_teams, new_entity_ids);
    context.tables.append(
        EntityType::CapitalShip, new_entity_ids.front().index(), spawn_data.healths());
    local_rows_.append(new_entity_ids, first_new_index);

    auto const fixed{
        context.tables.orientations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const stationary{
        context.tables.locations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const locations{spawn_data.locations().resolve()};
    auto const rotations{spawn_data.rotations().resolve()};

    require(n_to_add <= changes.max_size() - changes.size(), "Spawn event storage exhausted");
    changes.reserve(changes.size() + n_to_add);
    auto const batch{changes.unchecked_add_uninitialised(n_to_add)};
    auto const kinds{batch.kinds()};
    auto const change_locations{batch.locations()};
    auto const change_rotations{batch.rotations()};
    auto const teams{batch.teams()};
    auto const ids{batch.ids()};

    for (std::uint32_t i{}; i < n_to_add; ++i) {
        stationary.set(i, locations[i]);
        fixed.set(i, rotations[i]);
        kinds[i] = EntityFrameChangeKind::Spawn;
        change_locations[i] = locations[i];
        change_rotations[i] = rotations[i];
        teams[i] = spawn_teams[i];
        ids[i] = new_entity_ids[i];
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

    auto& changes{inputs.changes};
    require(inputs.removals.size() <= changes.max_size() - changes.size(),
            "Removal event storage exhausted");
    auto const count{static_cast<std::uint32_t>(inputs.removals.size())};
    changes.reserve(changes.size() + count);
    auto const batch{changes.unchecked_add_defaulted(count)};
    std::ranges::fill(batch.kinds(), EntityFrameChangeKind::Remove);
    std::ranges::copy(inputs.removals, batch.ids().begin());

    inputs.tables.remove(inputs.removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : inputs.removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.num() - 1])};
        entities_.remove_at_swap(row, 1);
    }
}

} // namespace capital_ships
