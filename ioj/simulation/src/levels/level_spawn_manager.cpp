#include "ioj/sim/levels/level_spawn_manager.h"

#include <ioj/diagnostics.h>
#include <ioj/profiling/scope.h>
#include <ioj/sim/capital_ships/spawn_interface.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/levels/fighter_launch_column.h>
#include <ioj/sim/levels/level_entity_ref.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/turrets/spawn_interface.h>
#include <ioj/sim/vector_projections.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <span>
#include <utility>

namespace ioj::sim {
LevelSpawnManager::LevelSpawnManager(std::span<settings::FighterLaunchPoint const> launch_points,
                                     std::uint16_t column_launch_count,
                                     EntityCount max_live_carrier_fighters,
                                     TeamCount team_count,
                                     float clearance_buffer)
    : fighters_per_carrier_launch_{launch_points.empty()
                                       ? column_launch_count
                                       : static_cast<SpawnRequestCount>(launch_points.size())}
    , max_live_carrier_fighters_per_team_{team_count == 0 ? 0
                                                          : max_live_carrier_fighters / team_count}
    , clearance_buffer_{clearance_buffer} {
    if (!std::in_range<SpawnRequestCount>(launch_points.size())) {
        fatal_error("Fighters per carrier launch exceeds 65535");
    }

    launch_points_.push_back(launch_points);
}

void LevelSpawnManager::initialise(std::uint32_t const entity_count) noexcept {
    if (entity_count < entity_ids_.size()) {
        entity_ids_.remove_suffix(entity_ids_.size() - entity_count);
    } else if (entity_count > entity_ids_.size()) {
        entity_ids_.add_defaulted(entity_count - entity_ids_.size());
    }
}

void LevelSpawnManager::set_entity_id(LevelEntityRef const entity_index,
                                      EntityId const id) noexcept {
    assert(entity_index.index() < entity_ids_.size());
    assert(id.is_valid());
    assert(!entity_ids_[entity_index.index()].is_valid());
    entity_ids_[entity_index.index()] = id;
}

void LevelSpawnManager::process_event(EventHandle const event,
                                      LevelEventManager const& events,
                                      LevelSpawnContext const& level) {
    SpawnContext const context{level.fighter_inputs.entity_tables,
                               level.fighter_inputs.ledger,
                               level.fighter_inputs.clock};
    auto const range{events.spawn_event(event)};
    auto const& groups{events.spawn_groups()};
    assert(range.offset <= groups.size() && range.count <= groups.size() - range.offset);
    auto const types{groups.types(range.offset)};
    auto const offsets{groups.offsets(range.offset)};
    auto const counts{groups.counts(range.offset)};
    auto const& fighters{events.fighter_spawns()};
    auto const& capitals{events.capital_spawns()};
    auto const& turrets{events.turret_spawns()};

    for (std::uint32_t index{}; index < range.count; ++index) {
        auto const offset{static_cast<std::uint32_t>(offsets[index])};
        auto const count{counts[index].value()};
        switch (types[index]) {
            case EntityType::Fighter:
                spawn_fighters(fighters, offset, count, level);
                break;
            case EntityType::CapitalShip:
                spawn_capitals(
                    capitals, offset, count, level.capitals, context, level.capital_changes);
                break;
            case EntityType::Turret:
                spawn_turrets(turrets, offset, count, level.turrets, context, level.turret_changes);
                break;
            default:
                fatal_error("Unsupported level spawn entity type");
        }
    }
}

void LevelSpawnManager::spawn_fighters(FighterSpawnQueue const& placements,
                                       std::uint32_t const first,
                                       std::uint32_t const count,
                                       LevelSpawnContext const& level) {
    auto const refs{placements.entity_indices(first)};
    if (entity_ids_[refs[0].index()].is_valid()) {
        return;
    }

    auto const ids{level.fighters.spawn(placements, first, count, level.fighter_inputs)};
    auto const spawned{ids.size()};
    for (std::uint32_t row{}; row < spawned; ++row) {
        set_entity_id(refs[row], ids[row]);
    }
}

void LevelSpawnManager::spawn_capitals(LevelCapitalSpawnEvents const& events,
                                       std::uint32_t const first,
                                       std::uint32_t const count,
                                       capital_ships::Sim& capital_ships,
                                       SpawnContext const context,
                                       EntityFrameChanges& changes) {
    auto const entity_indices{events.entity_indices(first)};
    if (entity_ids_[entity_indices[0].index()].is_valid()) {
        return;
    }
    auto const ids{capital_ships::SpawnInterface{capital_ships}.register_ships(
        events, first, count, context, changes)};
    auto const spawned{ids.size()};
    auto const initial_delays{events.initial_fighter_spawn_delays(first)};
    auto const cooldowns{events.fighter_spawn_cooldowns(first)};

    for (std::uint32_t i{}; i < spawned; ++i) {
        set_entity_id(entity_indices[i], ids[i]);
        fighter_spawn_sources_.push_back(
            FighterSpawnSource{ids[i], initial_delays[i], cooldowns[i]});
    }
}

void LevelSpawnManager::queue_fighter_spawns(float const dt,
                                             EntityTables const& tables,
                                             EntityAABBs const& bounds) {
    IOJ_PROFILE_SCOPE("LevelSpawnManager::queue_fighter_spawns");
    auto const teams{tables.teams().values(EntityType::CapitalShip)};
    auto const rows{tables.rows(EntityType::CapitalShip)};
    auto const locations{tables.locations(EntityType::CapitalShip)};
    auto const orientations{tables.orientations(EntityType::CapitalShip)};
    auto const removed = std::ranges::remove_if(
        fighter_spawn_sources_, [rows](FighterSpawnSource const& source) noexcept {
            return rows[source.capital_id.index()] == EntityTables::missing_row;
        });
    fighter_spawn_sources_.remove_suffix(static_cast<std::uint32_t>(removed.size()));

    for (auto& source : fighter_spawn_sources_) {
        source.remaining_delay -= dt;
        if (source.remaining_delay > 0.f) {
            continue;
        }

        source.remaining_delay = source.cooldown;
        auto const team{teams[source.capital_id.index()]};
        if (fighters_per_carrier_launch_ == 0) {
            continue;
        }

        auto const row{rows[source.capital_id.index()]};
        auto const location{locations[row]};
        auto const rotation{orientations[row]};
        carrier_launches_.push_back(
            {team,
             fighter_launch_frame(
                 bounds, location, rotation, clearance_buffer_, launch_points_.empty())});
    }
}

void LevelSpawnManager::commit_carrier_launches(LevelSpawnContext const& level) {
    IOJ_PROFILE_SCOPE("LevelSpawnManager::commit_carrier_launches");
    for (auto const& launch : carrier_launches_) {
        auto const remaining{max_live_carrier_fighters_per_team_ -
                             level.fighters.live_carrier_fighters_[launch.team]};
        assert(remaining >= 0);
        auto const count{static_cast<SpawnRequestCount>(
            std::min<EntityCount>(fighters_per_carrier_launch_, remaining))};
        if (count == 0) {
            continue;
        }

        spawn_carrier_fighters(launch, count, level);
    }
    carrier_launches_.clear();
}

void LevelSpawnManager::spawn_carrier_fighters(CarrierLaunch const& launch,
                                               SpawnRequestCount count,
                                               LevelSpawnContext const& level) {
    launch_placements_.reserve(count);
    auto const first{launch_placements_.unchecked_add_uninitialised(count)};
    std::fill_n(launch_placements_.entity_indices(first), count, LevelEntityRef{});
    std::fill_n(launch_placements_.teams(first), count, launch.team);

    auto const locations{sim::locations(launch_placements_).slice(first, count)};
    auto const directions{sim::directions(launch_placements_).slice(first, count)};

    for (SpawnRequestCount slot{}; slot < count; ++slot) {
        auto const point{launch.frame.point(launch_points_, slot)};
        locations.set(slot, point.position);
        directions.set(slot, point.direction);
    }

    level.fighters.spawn(launch_placements_, first, count, level.fighter_inputs);
    launch_placements_.reset();
}

void LevelSpawnManager::spawn_turrets(LevelTurretSpawnEvents const& events,
                                      std::uint32_t const first,
                                      std::uint32_t const count,
                                      turrets::Sim& turrets,
                                      SpawnContext const context,
                                      EntityFrameChanges& changes) {
    auto const entity_indices{events.entity_indices(first)};
    if (entity_ids_[entity_indices[0].index()].is_valid()) {
        return;
    }
    auto const ids{
        turrets::SpawnInterface{turrets}.register_turrets(events, first, count, context, changes)};
    auto const spawned{ids.size()};

    for (std::uint32_t i{}; i < spawned; ++i) {
        set_entity_id(entity_indices[i], ids[i]);
    }
}

}
