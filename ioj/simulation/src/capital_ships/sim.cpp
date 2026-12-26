#include "ioj/sim/capital_ships/sim.h"

#include <ioj/require.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/vector_projections.h>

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
    return entities_.size();
}

/* **************************************** */
// Ship spawning
/* **************************************** */
auto Sim::register_ships(LevelCapitalSpawnEvents const& spawn_data,
                         std::uint32_t const first,
                         std::uint32_t const count,
                         SpawnContext const context,
                         EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::register_ships");
    assert(first <= spawn_data.size() && count <= spawn_data.size() - first);
    auto const available{context.tables.available(EntityType::CapitalShip, context.ledger)};
    auto const n_to_add{std::min(count, available)};
    if (n_to_add == 0) {
        return {};
    }

    assert(is_preparation_mutation_allowed(context.clock));
    entities_.reserve(entities_.size() + n_to_add);
    auto const first_new_index{entities_.unchecked_add_uninitialised(n_to_add)};

    auto const spawn_teams{std::span{spawn_data.teams(first), n_to_add}};
    auto const new_entity_ids{std::span{entities_.entity_ids(first_new_index), n_to_add}};
    context.ledger.record_spawns(
        context.tables.teams(), EntityType::CapitalShip, spawn_teams, new_entity_ids);
    context.tables.append(EntityType::CapitalShip,
                          new_entity_ids.front().index(),
                          std::span{spawn_data.healths(first), n_to_add});
    local_rows_.append(new_entity_ids, first_new_index);

    auto const fixed{
        context.tables.orientations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const stationary{
        context.tables.locations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const locations{sim::locations(spawn_data).slice(first, n_to_add)};
    auto const rotations{sim::rotations(spawn_data).slice(first, n_to_add)};

    require(n_to_add <= changes.max_size() - changes.size(), "Spawn event storage exhausted");
    changes.reserve(changes.size() + n_to_add);
    auto const first_change{changes.unchecked_add_uninitialised(n_to_add)};
    auto const kinds{changes.kinds(first_change)};
    auto const change_locations{changes.locations(first_change)};
    auto const change_rotations{changes.rotations(first_change)};
    auto const teams{changes.teams(first_change)};
    auto const ids{changes.ids(first_change)};

    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const location{locations[i]};
        auto const rotation{rotations[i]};
        stationary.set(i, location);
        fixed.set(i, rotation);
        kinds[i] = EntityFrameChangeKind::Spawn;
        change_locations[i] = location;
        change_rotations[i] = rotation;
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
    auto const first_change{changes.unchecked_add_uninitialised(count)};
    std::fill_n(changes.kinds(first_change), count, EntityFrameChangeKind::Remove);
    std::ranges::copy(inputs.removals, changes.ids(first_change));

    inputs.tables.remove(inputs.removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : inputs.removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.size() - 1])};
        entities_.unchecked_remove_at_swap(row);
    }
}

} // namespace capital_ships
