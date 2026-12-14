#include <ioj/sim/entities/entity_tables.h>

#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/missiles/missile_entities.h>
#include <ioj/sim/turrets/turret_entity_data.h>
#include <ioj/single_allocation/removal.h>

#include <algorithm>
#include <cassert>
#include <functional>
#include <vector>

namespace ioj::sim {
EntityTables::EntityTables(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
    : executors{memory}
    , motion_{memory, limits}
    , stationary_locations_{memory, limits}
    , turning_orientations_{memory, limits}
    , fixed_orientations_{memory, limits}
    , team_agent_health_{memory}
    , team_agent_teams_{memory}
    , rows_by_id_(entity_identity_capacity, missing_row, &memory) {
    team_agent_health_.set_num(team_agent_layout.capacity);
    team_agent_teams_.set_num(team_agent_layout.capacity);
}

auto EntityTables::available(EntityType type, EntityLedger const& ledger) const -> std::uint32_t {
    assert(is_moving(type) || is_stationary(type));
    auto const slots{is_moving(type) ? motion_.available(type)
                                     : stationary_locations_.available(type)};
    return std::min(slots, entity_lifetime_capacities[type] - ledger.issued_counts()[type]);
}

void EntityTables::append(EntityType type, std::span<EntityId const> ids) {
    assert(is_moving(type) || is_stationary(type));
    auto next_row{is_moving(type) ? motion_.append(type, ids.size())
                                  : stationary_locations_.append(type, ids.size())};

    if (is_turning(type)) {
        turning_orientations_.append(type, ids.size());
    } else if (is_fixed_orientation(type)) {
        fixed_orientations_.append(type, ids.size());
    }

    auto const offset{entity_identity_offsets[type]};
    for (auto const id : ids) {
        assert(id.entity_type() == type && is_entity_identity_offset(id));
        auto& row{rows_by_id_[offset + id.index()]};
        assert(row == missing_row);
        row = next_row++;
    }
}

void EntityTables::scatter_health(EntityRuns const& batch, std::span<Health const> input) {
    assert(input.size() == batch.ids.size());
    auto const values{team_agent_health_.values()};

    for (auto const& run : batch.populated()) {
        assert(is_team_agent(run.type));
        auto const offset{team_agent_layout.offsets[run.type]};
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
    assert(locations(type).num() == ids.size());
    assert(!(is_turning(type) || is_fixed_orientation(type)) ||
           orientations(type).num() == ids.size());

    auto const size{static_cast<std::uint32_t>(ids.size())};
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

    if (is_moving(type)) {
        motion_.remove_at_swap(type, removed);
    } else {
        stationary_locations_.remove_at_swap(type, removed);
    }

    if (is_turning(type)) {
        turning_orientations_.remove_at_swap(type, removed);
    } else if (is_fixed_orientation(type)) {
        fixed_orientations_.remove_at_swap(type, removed);
    }

    soa_storage_detail::for_each_removal_run(
        size, removed, [&](auto destination, auto source, auto count) {
            for (std::uint32_t i{}; i < count; ++i) {
                rows_by_id_[offset + ids[source + i].index()] = destination + i;
            }
        });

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
    mine_ids.resize(mine_ids.size() - removed.size());
}
} // namespace ioj::sim
