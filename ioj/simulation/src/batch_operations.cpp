#include "ioj/sim/batch_operations.h"

#include <ioj/column_math.h>
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/missiles/missile_entities.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/turrets/turret_entity_data.h>
#include <ioj/single_allocation/removal.h>

#include <algorithm>
#include <cassert>
#include <functional>
#include <vector>

namespace ioj::sim {
EntityTables::EntityTables(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
    : executors{memory}
    , concurrent_capacities_{concurrent_capacities(limits)}
    , motion_{memory}
    , stationary_locations_{memory}
    , turning_orientations_{memory}
    , fixed_orientations_{memory}
    , hull_health_{memory}
    , hull_teams_{memory}
    , rows_by_id_(entity_identity_capacity, missing_row, &memory) {
    auto const allocate{[&](auto& table, auto& offsets, auto const& types) {
        std::uint32_t capacity{};
        for (auto const type : types) {
            offsets[type] = capacity;
            capacity += concurrent_capacities_[type];
        }
        table.set_num(capacity);
    }};
    allocate(motion_, location_offsets_, entity_type_moving_values);
    allocate(stationary_locations_, location_offsets_, entity_type_stationary_values);
    allocate(turning_orientations_, orientation_offsets_, entity_type_turning_values);
    allocate(fixed_orientations_, orientation_offsets_, entity_type_fixed_orientation_values);
    hull_health_.set_num(hull_layout.capacity);
    hull_teams_.set_num(hull_layout.capacity);
}

void EntityTables::append(EntityType type, std::span<EntityId const> ids) {
    auto& size{live_counts_[type]};
    assert(type != EntityType::PlayerShip && ids.size() <= concurrent_capacities_[type] - size);
    auto const offset{entity_identity_offsets[type]};
    for (auto const id : ids) {
        assert(id.entity_type() == type && is_entity_identity_offset(id));
        auto& row{rows_by_id_[offset + id.index()]};
        assert(row == missing_row);
        row = size++;
    }
}

void EntityTables::scatter_health(EntityRuns const& batch, std::span<Health const> input) {
    assert(input.size() == batch.ids.size());
    auto const values{hull_health_.values()};
    for (auto const& run : batch.populated()) {
        assert(is_hull(run.type));
        auto const offset{hull_layout.offsets[run.type]};
        auto const count{static_cast<std::uint32_t>(run.ids.size())};
        for (std::uint32_t i{}; i < count; ++i) {
            values[offset + run.ids[i].index()] = input[run.caller_index(i)];
        }
    }
}

auto EntityTables::retire(EntityType type,
                          std::span<EntityId const> ids,
                          std::span<EntityId const> victims,
                          std::pmr::memory_resource& scratch) -> std::pmr::vector<std::uint32_t> {
    auto& size{live_counts_[type]};
    assert(size == ids.size());
    auto const offset{entity_identity_offsets[type]};
    std::pmr::vector<std::uint32_t> removed{&scratch};
    removed.reserve(victims.size());
    for (auto const id : victims) {
        assert(id.entity_type() == type);
        auto& row{rows_by_id_[offset + id.index()]};
        assert(row < size && ids[row] == id);
        removed.push_back(row);
        row = missing_row;
    }
    std::ranges::sort(removed, std::greater{});

    // Apply the owner's swap runs within this type's fixed ranges.
    soa_storage_detail::for_each_removal_run(
        size, removed, [&](auto destination, auto source, auto count) {
            auto const move_rows{[&](auto& table, std::uint32_t base) {
                table.copy_elements(base + destination, table, base + source, count);
            }};
            if (is_moving(type)) {
                move_rows(motion_, location_offsets_[type]);
            } else {
                move_rows(stationary_locations_, location_offsets_[type]);
            }
            if (is_turning(type)) {
                move_rows(turning_orientations_, orientation_offsets_[type]);
            } else if (is_fixed_orientation(type)) {
                move_rows(fixed_orientations_, orientation_offsets_[type]);
            }
            for (std::uint32_t i{}; i < count; ++i) {
                rows_by_id_[offset + ids[source + i].index()] = destination + i;
            }
        });

    size -= static_cast<std::uint32_t>(removed.size());
    return removed;
}

void EntityTables::remove_fighters(FighterEntityData& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    auto const removed{retire(EntityType::Fighter, owner.entity_ids(), ids, scratch)};
    owner.remove_at_swap(removed);
}

void EntityTables::remove_capitals(CapitalEntityData& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    auto const removed{retire(EntityType::CapitalShip, owner.entity_ids(), ids, scratch)};
    owner.remove_at_swap(removed);
}

void EntityTables::remove_turrets(TurretEntityData& owner,
                                  std::span<EntityId const> ids,
                                  std::pmr::memory_resource& scratch) {
    auto const removed{retire(EntityType::Turret, owner.entity_ids(), ids, scratch)};
    owner.remove_at_swap(removed);
}

void EntityTables::remove_missiles(MissileEntities& owner,
                                   std::span<EntityId const> ids,
                                   std::pmr::memory_resource& scratch) {
    auto const removed{retire(EntityType::Missile, owner.entity_ids(), ids, scratch)};
    owner.remove_at_swap(removed);
}

void EntityTables::remove_mines(std::pmr::vector<EntityId>& mine_ids,
                                std::span<EntityId const> victims,
                                std::pmr::memory_resource& scratch) {
    auto const removed{retire(EntityType::Mine, mine_ids, victims, scratch)};
    soa_storage_detail::for_each_removal_run(
        static_cast<std::uint32_t>(mine_ids.size()),
        removed,
        [&](auto destination, auto source, auto count) {
            std::copy_n(mine_ids.begin() + source, count, mine_ids.begin() + destination);
        });
    mine_ids.resize(live_counts_[EntityType::Mine]);
}

namespace {
void gather_run(EntityTables const& tables,
                EntityTypeRun const& run,
                vectors3f::View output,
                vectors3f::View speeds,
                std::span<std::uint8_t> found) {
    auto const positions{tables.locations(run.type)};
    auto const velocities{is_moving(run.type) && !speeds.is_empty()
                              ? tables.motion(run.type).view_velocities().resolve()
                              : vectors3f::ConstView{}};
    auto const rows{tables.rows(run.type)};
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const index{run.ids[i].index()};
        auto const dest{run.caller_index(i)};
        auto const source{index < rows.size() ? rows[index] : EntityTables::missing_row};
        auto const present{source != EntityTables::missing_row};
        output.set(dest, present ? positions[source] : Vector3f{});
        if (!speeds.is_empty()) {
            speeds.set(dest, present && !velocities.is_empty() ? velocities[source] : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = present;
        }
    }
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
            gather_run(tables, run, positions, velocities, found);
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
    auto const locations{tables.locations(type)};
    auto const rows{tables.rows(type)};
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
        deaths.add(reason, id, killer, locations[rows[id.index()]]);
        removals.push_back(id);
    }
}
}
