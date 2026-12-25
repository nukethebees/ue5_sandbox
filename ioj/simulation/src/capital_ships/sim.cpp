#include "ioj/sim/capital_ships/sim.h"

#include <ioj/column_math.h>
#include <ioj/require.h>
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
    return entities_.size();
}

/* **************************************** */
// Ship spawning
/* **************************************** */
auto Sim::register_ships(LevelCapitalSpawnEvents::View<true> const requested,
                         SpawnContext const context,
                         EntityFrameChanges& changes) -> std::span<EntityId const> {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::register_ships");
    auto const available{context.tables.available(EntityType::CapitalShip, context.ledger)};
    auto const n_to_add{std::min(requested.size(), available)};
    auto const spawn_data{requested.slice(0, n_to_add)};
    if (n_to_add == 0) {
        return {};
    }

    auto const first_new_index{entities_.size()};
    assert(is_preparation_mutation_allowed(context.clock));
    entities_.reserve(first_new_index + n_to_add);

    auto const spawn_teams{spawn_data.teams()};
    auto const new_entity_ids{entities_.unchecked_add_uninitialised(n_to_add).entity_ids()};
    context.ledger.record_spawns(
        context.tables.teams(), EntityType::CapitalShip, spawn_teams, new_entity_ids);
    context.tables.append(
        EntityType::CapitalShip, new_entity_ids.front().index(), spawn_data.healths());
    local_rows_.append(new_entity_ids, first_new_index);

    auto const fixed{
        context.tables.orientations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const stationary{
        context.tables.locations(EntityType::CapitalShip).slice(first_new_index, n_to_add)};
    auto const locations{spawn_data.locations()};
    auto const rotations{spawn_data.rotations()};
    auto const rotations_xs{rotations.xs()};
    auto const rotations_ys{rotations.ys()};
    auto const rotations_zs{rotations.zs()};
    auto const rotations_ws{rotations.ws()};
    auto const fixed_xs{fixed.xs()};
    auto const fixed_ys{fixed.ys()};
    auto const fixed_zs{fixed.zs()};
    auto const fixed_ws{fixed.ws()};

    require(n_to_add <= changes.max_size() - changes.size(), "Spawn event storage exhausted");
    changes.reserve(changes.size() + n_to_add);
    auto const batch{changes.unchecked_add_uninitialised(n_to_add)};
    auto const kinds{batch.kinds()};
    auto const change_locations{batch.locations()};
    auto const change_rotations{batch.rotations()};
    auto const teams{batch.teams()};
    auto const ids{batch.ids()};

    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const location{vector_at(locations, i)};
        auto const rotation{
            Quaternion4f{rotations_xs[i], rotations_ys[i], rotations_zs[i], rotations_ws[i]}};
        set_vector(stationary, i, location);
        fixed_xs[i] = rotation.x();
        fixed_ys[i] = rotation.y();
        fixed_zs[i] = rotation.z();
        fixed_ws[i] = rotation.w();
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
    auto const batch{changes.unchecked_add_defaulted(count)};
    std::ranges::fill(batch.kinds(), EntityFrameChangeKind::Remove);
    std::ranges::copy(inputs.removals, batch.ids().begin());

    inputs.tables.remove(inputs.removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : inputs.removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.size() - 1])};
        entities_.unchecked_remove_at_swap(row);
    }
}

} // namespace capital_ships
