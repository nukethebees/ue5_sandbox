#include "ioj/sim/capital_ships/sim.h"

#include <ioj/column_math.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/sim/tasks/capital_cohesion.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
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
    auto const orientations{inputs.tables.orientations.const_view<EntityType::CapitalShip>()};
    auto const locations{inputs.tables.locations.const_view<EntityType::CapitalShip>()};
    auto const velocities{inputs.tables.velocities.view<EntityType::CapitalShip>()};
    auto const half_size{collision::grid_half_size(inputs.grid)};
    // The grid rebuild rounds the translated hull centre and its extents separately to float.
    auto const inset{half_size * (4.f * std::numeric_limits<float>::epsilon())};
    auto const dt{static_cast<double>(inputs.dt)};
    auto const step{inputs.cohesion.speed() * dt};
    auto const count{rows.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const id{ids[row]};
        auto const location{locations[id]};
        auto const velocity{velocities[id]};
        auto const goal{inputs.cohesion.goal(id)};
        if (goal && (*goal == location || step <= 0.)) {
            velocities.set(id, {});
            continue;
        }
        if (!goal && velocity == Vector3d{}) {
            continue;
        }

        auto const orientation{orientations[id]};
        auto const hull{collision::make_entity_world_bounds(
            inputs.local_bounds, EntityType::CapitalShip, {}, Quaternion4f{orientation})};
        auto const lower{component_min(location, Vector3d{-half_size - hull.min + inset})};
        auto const upper{component_max(location, Vector3d{half_size - hull.max - inset})};
        auto const destination{goal.value_or(location + velocity * dt)};
        auto const bounded_goal{clamped(destination, lower, upper)};
        auto const next{goal ? move_towards(location, bounded_goal, step) : bounded_goal};
        if (goal || next != destination) {
            velocities.set(id, (next - location) / dt);
        }
        if (next == location) {
            continue;
        }

        inputs.overlap_candidates.push_back(id);
        inputs.changes.add(EntityFrameChangeKind::Move,
                           row,
                           Vector3f{next},
                           Rotator3f{to_rotator(orientation)},
                           teams[row],
                           id);
    }
}

// Resolution
void Sim::resolve_damage_events(ResolutionInputs const inputs) {

    SANDBOX_PROFILE_SCOPE("capital_ships::Sim::resolve_damage_events");
    auto const healths{inputs.tables.health.view<EntityType::CapitalShip>()};
    sim::resolve_damage_events(inputs.damage,
                               EntityType::CapitalShip,
                               max_health_,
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
    auto const rotations{spawn_data.view_rotations().resolve()};
    auto const teams{entities.teams()};
    auto const entity_ids{entities.entity_ids()};
    for (std::uint32_t i{}; i < n_to_add; ++i) {
        auto const index{first_new_index + i};
        context.tables.locations.initialise(entity_ids[index], Vector3d{locations[i]});
        context.tables.velocities.initialise(entity_ids[index]);
        auto const rotation{rotation_at(rotations, i)};
        context.tables.orientations.initialise(entity_ids[index],
                                               Quaternion4d{to_quaternion(rotation)});
        changes.add(EntityFrameChangeKind::Spawn,
                    index,
                    locations[i],
                    rotation,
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
    std::ranges::copy(spawn_data.teams(), appended.teams().begin());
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
