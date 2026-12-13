#include "ioj/sim/batch_operations.h"

#include <ioj/column_math.h>
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/mines/mine_entities.h>
#include <ioj/sim/missiles/missile_entities.h>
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

void EntityTables::scatter_health(EntityRuns const& batch, std::span<Health const> input) {
    assert(input.size() == batch.ids.size());
    auto const values{health_.values()};
    for (auto const& run : batch.populated()) {
        assert(is_hull(run.type));
        auto const offset{health_layout.offsets[run.type]};
        auto const count{static_cast<std::uint32_t>(run.ids.size())};
        for (std::uint32_t i{}; i < count; ++i) {
            values[offset + run.ids[i].index()] = input[run.caller_index(i)];
        }
    }
}

void EntityTables::add_fighters(std::span<EntityId const> ids) {
    dense_[EntityType::Fighter].add_defaulted(ids, motion_[EntityType::Fighter], turning_);
}

void EntityTables::add_capitals(std::span<EntityId const> ids) {
    dense_[EntityType::CapitalShip].add_defaulted(
        ids, stationary_[EntityType::CapitalShip], fixed_[EntityType::CapitalShip]);
}

void EntityTables::add_turrets(std::span<EntityId const> ids) {
    dense_[EntityType::Turret].add_defaulted(
        ids, stationary_[EntityType::Turret], fixed_[EntityType::Turret]);
}

void EntityTables::add_missiles(std::span<EntityId const> ids) {
    dense_[EntityType::Missile].add_defaulted(
        ids, motion_[EntityType::Missile], fixed_[EntityType::Missile]);
}

void EntityTables::add_mines(std::span<EntityId const> ids) {
    dense_[EntityType::Mine].add_defaulted(ids, stationary_[EntityType::Mine]);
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
    dense_[EntityType::Fighter].retire(owner, ids, scratch, motion_[EntityType::Fighter], turning_);
}

void EntityTables::remove_capitals(CapitalEntityData& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    dense_[EntityType::CapitalShip].retire(
        owner, ids, scratch, stationary_[EntityType::CapitalShip], fixed_[EntityType::CapitalShip]);
}

void EntityTables::remove_turrets(TurretEntityData& owner,
                                  std::span<EntityId const> ids,
                                  std::pmr::memory_resource& scratch) {
    dense_[EntityType::Turret].retire(
        owner, ids, scratch, stationary_[EntityType::Turret], fixed_[EntityType::Turret]);
}

void EntityTables::remove_missiles(MissileEntities& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    dense_[EntityType::Missile].retire(
        owner, ids, scratch, motion_[EntityType::Missile], fixed_[EntityType::Missile]);
}

void EntityTables::remove_mines(MineEntities& owner,
                                std::span<EntityId const> ids,
                                std::pmr::memory_resource& scratch) {
    dense_[EntityType::Mine].retire(owner, ids, scratch, stationary_[EntityType::Mine]);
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
        assert(is_moving(run.type));
        auto& block{motion_[run.type]};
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

namespace {
template <typename Value>
void gather_hulls(EntityRuns const& batch, std::span<Value> output, auto columns) {
    assert(output.size() == batch.ids.size());
    auto const gather_run{[&](EntityTypeRun const& run) {
        auto const source{columns(run.type)};
        auto const count{static_cast<std::uint32_t>(run.ids.size())};
        for (std::uint32_t i{}; i < count; ++i) {
            auto const slot{run.ids[i].index()};
            output[run.caller_index(i)] = slot < source.size() ? source[slot] : Value{};
        }
    }};
    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        gather_run(run);
        processed += static_cast<std::uint32_t>(run.ids.size());
    }
    auto const count{output.size()};
    for (auto i{processed}; i < count; ++i) {
        output[batch.output_row(i)] = {};
    }
}
}

void gather_health(EntityTables const& tables, EntityRuns const& batch, std::span<Health> output) {
    gather_hulls(batch, output, [&](EntityType type) { return tables.healths(type); });
}

void gather_teams(EntityLedger const& ledger, EntityRuns const& batch, std::span<Team> output) {
    gather_hulls(batch, output, [&](EntityType type) { return ledger.teams(type); });
}

void gather_orientations(EntityTables const& tables,
                         PlayerSpatialData const& player,
                         EntityRuns const& batch,
                         quaternion4fs::View output) {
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

void gather_motion(EntityTables const& tables,
                   PlayerSpatialData const& player,
                   EntityRuns const& batch,
                   vectors3f::View positions,
                   vectors3f::View velocities,
                   std::span<std::uint8_t> found) {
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

void resolve_damage_events(DamageBatch damage,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& deaths) {
    SANDBOX_PROFILE_SCOPE("resolve_damage_events");
    if (damage.recipients.empty()) {
        return;
    }

    auto const events{damage.events.resolve()};
    auto const ids{events.damaged_entities()};
    auto const amounts{events.damage_amounts()};
    auto const instigators{events.instigators()};
    auto const type{ids.front().entity_type()};
    auto const healths{tables.healths(type)};
    for (auto const range : damage.recipients) {
        auto const id{ids[range.offset]};
        auto lethal{range.offset};
        if (!healths.empty()) {
            lethal = apply_damage(healths[id.index()], amounts, range);
            if (lethal == range.end()) {
                continue;
            }
        }

        auto const killer{type == EntityType::Mine ? EntityId{} : instigators[lethal]};
        auto const reason{killer.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
        deaths.add(reason, id, killer, tables.location(id));
        removals.push_back(id);
    }
}
}
