#include "ioj/sim/batch_operations.h"

#include <ioj/column_math.h>
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/mine_entities.h>
#include <ioj/sim/missile_entities.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/turrets/turret_entity_data.h>

#include <cassert>

namespace ioj::sim {
void EntityTables::add_defaulted(EntityRuns const& batch) {
    for (auto const& run : batch.populated()) {
        auto const ids{run.ids};
        switch (run.type) {
            case EntityType::Fighter:
                add_fighters(ids);
                break;
            case EntityType::CapitalShip:
                add_capitals(ids);
                break;
            case EntityType::Turret:
                add_turrets(ids);
                break;
            case EntityType::Missile:
                add_missiles(ids);
                break;
            case EntityType::Mine:
                add_mines(ids);
                break;
            case EntityType::PlayerShip:
                break;
        }
    }
}

void EntityTables::add_hulls(EntityType type, std::span<EntityId const> ids) {
    storage_.health.add_defaulted(type, ids);
    storage_.teams.add_defaulted(type, ids);
}

void EntityTables::add_fighters(std::span<EntityId const> ids) {
    add_hulls(EntityType::Fighter, ids);
    dense_[EntityType::Fighter].add_defaulted(
        ids, storage_.motion.block(EntityType::Fighter), storage_.turning);
}

void EntityTables::add_capitals(std::span<EntityId const> ids) {
    add_hulls(EntityType::CapitalShip, ids);
    dense_[EntityType::CapitalShip].add_defaulted(
        ids,
        storage_.stationary.block(EntityType::CapitalShip),
        storage_.fixed.block(EntityType::CapitalShip));
}

void EntityTables::add_turrets(std::span<EntityId const> ids) {
    add_hulls(EntityType::Turret, ids);
    dense_[EntityType::Turret].add_defaulted(ids,
                                             storage_.stationary.block(EntityType::Turret),
                                             storage_.fixed.block(EntityType::Turret));
}

void EntityTables::add_missiles(std::span<EntityId const> ids) {
    dense_[EntityType::Missile].add_defaulted(
        ids, storage_.motion.block(EntityType::Missile), storage_.fixed.block(EntityType::Missile));
}

void EntityTables::add_mines(std::span<EntityId const> ids) {
    dense_[EntityType::Mine].add_defaulted(ids, storage_.stationary.block(EntityType::Mine));
}

void EntityTables::remove(EntityRuns const& batch,
                          FighterEntityData& fighters,
                          CapitalEntityData& capitals,
                          TurretEntityData& turrets,
                          MissileEntities& missiles,
                          MineEntities& mines,
                          std::pmr::memory_resource& scratch) {
    for (auto const& run : batch.populated()) {
        auto const ids{run.ids};
        switch (run.type) {
            case EntityType::Fighter:
                remove_fighters(fighters, ids, scratch);
                break;
            case EntityType::CapitalShip:
                remove_capitals(capitals, ids, scratch);
                break;
            case EntityType::Turret:
                remove_turrets(turrets, ids, scratch);
                break;
            case EntityType::Missile:
                remove_missiles(missiles, ids, scratch);
                break;
            case EntityType::Mine:
                remove_mines(mines, ids, scratch);
                break;
            case EntityType::PlayerShip:
                break;
        }
    }
}

void EntityTables::remove_fighters(FighterEntityData& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    dense_[EntityType::Fighter].retire(
        owner, ids, scratch, storage_.motion.block(EntityType::Fighter), storage_.turning);
}

void EntityTables::remove_capitals(CapitalEntityData& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    dense_[EntityType::CapitalShip].retire(owner,
                                           ids,
                                           scratch,
                                           storage_.stationary.block(EntityType::CapitalShip),
                                           storage_.fixed.block(EntityType::CapitalShip));
}

void EntityTables::remove_turrets(TurretEntityData& owner,
                                  std::span<EntityId const> ids,
                                  std::pmr::memory_resource& scratch) {
    dense_[EntityType::Turret].retire(owner,
                                      ids,
                                      scratch,
                                      storage_.stationary.block(EntityType::Turret),
                                      storage_.fixed.block(EntityType::Turret));
}

void EntityTables::remove_missiles(MissileEntities& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    dense_[EntityType::Missile].retire(owner,
                                       ids,
                                       scratch,
                                       storage_.motion.block(EntityType::Missile),
                                       storage_.fixed.block(EntityType::Missile));
}

void EntityTables::remove_mines(MineEntities& owner,
                                std::span<EntityId const> ids,
                                std::pmr::memory_resource& scratch) {
    dense_[EntityType::Mine].retire(
        owner, ids, scratch, storage_.stationary.block(EntityType::Mine));
}

void EntityTables::gather_motion(EntityTypeRun const& run,
                                 vectors3f::View output,
                                 vectors3f::View speeds,
                                 std::span<std::uint8_t> found) const {
    auto const positions{locations(run.type)};
    auto const velocities{is_moving(run.type) && !speeds.is_empty()
                              ? motion(run.type).view_velocities().resolve()
                              : vectors3f::ConstView{}};
    dense_[run.type].gather(run, positions, velocities, output, speeds, found);
}
void DenseOrder::gather(EntityTypeRun const& run,
                        vectors3f::ConstView positions,
                        vectors3f::ConstView velocities,
                        vectors3f::View output,
                        vectors3f::View speeds,
                        std::span<std::uint8_t> found) const {
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const id{run.ids[i]};
        auto const dest{run.caller_index(i)};
        auto const present{contains(id)};
        auto const source{present ? position(id) : 0u};
        output.set(dest, present ? positions[source] : Vector3f{});
        if (!speeds.is_empty()) {
            speeds.set(dest, present && !velocities.is_empty() ? velocities[source] : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = present;
        }
    }
}

void EntityTables::scatter_motion(EntityRuns const& batch,
                                  vectors3f::ConstView positions,
                                  vectors3f::ConstView velocities) {
    assert(batch.ids.size() == positions.num() && positions.num() == velocities.num());
    for (auto const& run : batch.populated()) {
        auto& block{storage_.motion.block(run.type)};
        dense_[run.type].scatter(run, positions, velocities, block.view());
    }
}

void DenseOrder::scatter(EntityTypeRun const& run,
                         vectors3f::ConstView positions,
                         vectors3f::ConstView velocities,
                         motion::CompactView destination) const {
    auto const output{destination.view_locations().resolve()};
    auto const speeds{destination.view_velocities().resolve()};
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const target{position(run.ids[i])};
        auto const source{run.caller_index(i)};
        output.set(target, positions[source]);
        speeds.set(target, velocities[source]);
    }
}

void EntityTables::gather_orientations(EntityTypeRun const& run, quaternion4fs::View output) const {
    auto const source{orientations(run.type)};
    auto const& index{dense_[run.type]};
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const id{run.ids[i]};
        output.set(run.caller_index(i),
                   index.contains(id) ? index.get(id, source) : Quaternion4f{});
    }
}

void EntityTables::scatter_orientations(EntityRuns const& batch, quaternion4fs::ConstView input) {
    assert(batch.ids.size() == input.num());
    for (auto const& run : batch.populated()) {
        auto const destination{orientations(run.type)};
        auto const& index{dense_[run.type]};
        auto const end{static_cast<std::uint32_t>(run.ids.size())};
        for (std::uint32_t i{}; i < end; ++i) {
            index.set(run.ids[i], destination, input[run.caller_index(i)]);
        }
    }
}

void EntityAccess::gather_orientations(EntityRuns const& batch, quaternion4fs::View output) const {
    assert(batch.ids.size() == output.num());
    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        auto const end{static_cast<std::uint32_t>(run.ids.size())};
        processed += end;
        if (is_turning(run.type) || is_fixed_orientation(run.type)) {
            tables.gather_orientations(run, output);
        } else {
            for (std::uint32_t i{}; i < end; ++i) {
                output.set(run.caller_index(i),
                           run.ids[i] == player.id ? player.orientation : Quaternion4f{});
            }
        }
    }
    auto const count{output.num()};
    for (auto i{processed}; i < count; ++i) {
        output.set(batch.output_row(i), Quaternion4f{});
    }
}

void EntityAccess::gather_motion(EntityRuns const& batch,
                                 vectors3f::View positions,
                                 vectors3f::View velocities,
                                 std::span<std::uint8_t> found) const {
    auto const count{positions.num()};
    assert(count == batch.ids.size() && (velocities.is_empty() || velocities.num() == count));
    assert(found.empty() || found.size() == count);
    auto const write_player{[&](std::uint32_t dest, bool live) {
        positions.set(dest, live ? player.location : Vector3f{});
        if (!velocities.is_empty()) {
            velocities.set(dest, live ? player.velocity : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = live;
        }
    }};
    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        auto const end{static_cast<std::uint32_t>(run.ids.size())};
        if (run.type == EntityType::PlayerShip) {
            for (std::uint32_t i{}; i < end; ++i) {
                write_player(run.caller_index(i), run.ids[i] == player.id);
            }
        } else {
            tables.gather_motion(run, positions, velocities, found);
        }
        processed += end;
    }
    for (auto i{processed}; i < count; ++i) {
        write_player(batch.output_row(i), false);
    }
}

void resolve_damage_events(DirectDamageEvents::CompactConstView damage_events,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& entity_death_info) {
    SANDBOX_PROFILE_SCOPE("resolve_damage_events");

    auto const n_direct_events{damage_events.num()};
    auto const removal_count{removals.size()};
    auto const death_count{entity_death_info.num()};
    removals.resize(removal_count + static_cast<std::size_t>(n_direct_events));
    entity_death_info.add_uninitialised(n_direct_events);

    auto current_removal_count{static_cast<std::uint32_t>(removal_count)};
    auto current_death_count{death_count};
    auto const damaged_entities{damage_events.damaged_entities()};
    auto const damage_amounts{damage_events.damage_amounts()};
    auto const instigators{damage_events.instigators()};
    auto const deaths{entity_death_info.view()};
    auto const death_reasons{deaths.reasons()};
    auto const victims{deaths.victims()};
    auto const killers{deaths.killers()};
    auto const death_locations{deaths.locations()};
    if (!n_direct_events) {
        return;
    }
    EntityTypeRun const run{damaged_entities.front().entity_type(), damaged_entities};
    apply_hull_damage(tables.healths(), run, damage_amounts, [&](std::size_t element, EntityId id) {
        removals[static_cast<std::size_t>(current_removal_count++)] = id;
        auto const instigator{instigators[element]};
        auto const reason{instigator.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
        death_reasons[current_death_count] = reason;
        victims[current_death_count] = id;
        killers[current_death_count] = instigator;
        death_locations[current_death_count] = tables.location(id);
        ++current_death_count;
    });
    removals.resize(static_cast<std::size_t>(current_removal_count));
    entity_death_info.set_num(current_death_count);
}

}
