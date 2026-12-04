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
// Preparation
void Sim::update_entity_lookup_table(EntityTables& tables, [[maybe_unused]] SimClock const& clock) {
    assert(is_preparation_mutation_allowed(clock));

    auto const rows{entities_.const_view()};
    tables.publish<EntityType::CapitalShip>(rows.entity_ids(), rows.teams(), max_health_);
}
void Sim::prepare_tick(EntityTables& tables, SimClock const& clock) {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::prepare_tick");
    update_entity_lookup_table(tables, clock);
}

// Action
void Sim::apply_movement(ActionInputs inputs) {
    auto const rows{entities_.const_view()};
    auto const ids{rows.entity_ids()};
    auto const teams{rows.teams()};
    auto const rotations{rows.view_rotations().resolve()};
    auto const locations{inputs.tables.locations.view<EntityType::CapitalShip>()};
    auto const velocities{inputs.tables.velocities.const_view<EntityType::CapitalShip>()};
    auto const count{rows.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const id{ids[row]};
        auto const velocity{velocities[id]};
        if (velocity == Vector3d{}) {
            continue;
        }

        auto& location{locations[id]};
        location += velocity * static_cast<double>(inputs.dt);
        inputs.overlap_candidates.push_back(id);
        inputs.changes.add(EntityFrameChangeKind::Move,
                           row,
                           Vector3f{location},
                           rotation_at(rotations, row),
                           teams[row],
                           id);
    }
}

// Resolution
void Sim::resolve_damage_events(ResolutionInputs const inputs) {

    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::resolve_damage_events");
    auto const healths{inputs.tables.health.view<EntityType::CapitalShip>()};
    sim::resolve_damage_events(inputs.damage_queue.events_for(EntityType::CapitalShip),
                               inputs.tables.lookups.for_type(EntityType::CapitalShip),
                               inputs.tables.locations.rows(EntityType::CapitalShip),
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
    spawn_ships(spawn_data);

    auto const spawn_teams{spawn_data.teams()};
    auto const spawn_healths{spawn_data.healths()};
    auto const new_entity_ids{entities_.right(n_to_add).entity_ids()};
    context.ledger.record_spawns(
        EntityType::CapitalShip, spawn_teams, spawn_healths, new_entity_ids);
    context.tables.health.initialise_entities<EntityType::CapitalShip>(new_entity_ids,
                                                                       spawn_healths);
    auto const entities{entities_.const_view()};
    auto const locations{spawn_data.view_locations().resolve()};
    auto const rotations{entities.view_rotations().resolve()};
    auto const teams{entities.teams()};
    auto const entity_ids{entities.entity_ids()};
    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const index{first_new_index + i};
        context.tables.locations.initialise(entity_ids[index], Vector3d{locations[i]});
        context.tables.velocities.initialise(entity_ids[index]);
        changes.add(EntityFrameChangeKind::Spawn,
                    index,
                    locations[i],
                    rotation_at(rotations, index),
                    teams[index],
                    entity_ids[index]);
    }
    return new_entity_ids;
}
void Sim::spawn_ships(LevelCapitalSpawnEvents::CompactConstView const spawn_data) {
    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::spawn_ships");
    spawn_data.validate();
    auto const n_to_add{spawn_data.num()};

    entities_.add_defaulted(n_to_add);
    auto const appended{entities_.right(n_to_add)};
    auto const appended_rotations{appended.view_rotations().resolve()};
    auto const appended_teams{appended.teams()};

    auto const spawn_data_rotations{spawn_data.view_rotations().resolve()};
    auto const spawn_data_teams{spawn_data.teams()};

    for (std::uint32_t index{}; index < n_to_add; ++index) {
        set_rotation(appended_rotations, index, rotation_at(spawn_data_rotations, index));
        appended_teams[index] = spawn_data_teams[index];
    }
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
                           Rotator3f{},
                           Team{},
                           entity_ids[index]);
    }

    inputs.tables.lookups.for_type(EntityType::CapitalShip)
        .retire_rows(entity_ids, inputs.local_indices_to_remove);
    entities_.remove_at_swap(inputs.local_indices_to_remove);
    inputs.tables.gather_motion(EntityType::CapitalShip, entities_.const_view().entity_ids());
}

} // namespace capital_ships
