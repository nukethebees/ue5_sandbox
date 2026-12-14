#include <ioj/sim/entities/entity_tables.h>

#include <ioj/sim/entities/entity_ledger.h>

#include <algorithm>
#include <cassert>
#include <utility>

namespace ioj::sim {
EntityTables::EntityTables(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
    : executors{memory}
    , rows_by_id_(entity_identity_capacity, missing_row, &memory)
    , healths_{memory}
    , teams_{memory}
    , motion_{memory, limits}
    , stationary_locations_{memory, limits}
    , turning_orientations_{memory, limits}
    , fixed_orientations_{memory, limits}
    , ids_by_row_{memory, limits} {
    healths_.set_num(team_agent_layout.capacity);
    teams_.set_num(team_agent_layout.capacity);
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

    ids_by_row_.append(type, ids.size());
    auto const dense{ids_by_row_.view(type).entity_ids()};
    auto const offset{entity_identity_offsets[type]};
    for (auto const id : ids) {
        assert(id.entity_type() == type && is_entity_identity_offset(id));
        auto& row{rows_by_id_[offset + id.index()]};
        assert(row == missing_row);
        dense[next_row] = id;
        row = next_row++;
    }
}

auto EntityTables::valid_removals(std::span<EntityId const> victims) const -> bool {
    if (victims.empty()) {
        return true;
    }

    auto const type{victims.front().entity_type()};
    if (!is_moving(type) && !is_stationary(type)) {
        return false;
    }

    auto const dense{ids(type)};
    auto const lookup{rows(type)};
    auto const end{victims.end()};
    for (auto it{victims.begin()}; it != end; ++it) {
        auto const id{*it};
        if (id.entity_type() != type || !is_entity_identity_offset(id)) {
            return false;
        }
        auto const row{lookup[id.index()]};
        if (row >= dense.size() || dense[row] != id || std::find(victims.begin(), it, id) != it) {
            return false;
        }
    }
    return true;
}

template <EntityType Type>
void EntityTables::remove_kind(std::span<EntityId const> victims) {
    auto dense{ids_by_row_.view(Type).entity_ids()};
    auto lookup{std::span{rows_by_id_}.subspan(entity_identity_offsets[Type],
                                               entity_lifetime_capacities[Type])};
    // A subspan of our dense IDs must be consumed from the back before a swap overwrites it.
    auto const aliases_dense{victims.data() == &dense[lookup[victims.front().index()]]};
    auto const count{victims.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const id{victims[aliases_dense ? count - 1 - i : i]};
        auto const row{lookup[id.index()]};
        if constexpr (is_moving(Type)) {
            motion_.remove_at_swap(Type, row);
        } else {
            stationary_locations_.remove_at_swap(Type, row);
        }
        if constexpr (is_turning(Type)) {
            turning_orientations_.remove_at_swap(Type, row);
        } else if constexpr (is_fixed_orientation(Type)) {
            fixed_orientations_.remove_at_swap(Type, row);
        }

        auto const moved{dense.back()};
        ids_by_row_.remove_at_swap(Type, row);
        lookup[moved.index()] = row;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        dense = dense.first(dense.size() - 1);
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        lookup[id.index()] = missing_row;
    }
}

void EntityTables::remove(std::span<EntityId const> victims) {
    assert(valid_removals(victims));
    if (victims.empty()) {
        return;
    }
    switch (victims.front().entity_type()) {
        using enum EntityType;
        case Fighter:
            return remove_kind<Fighter>(victims);
        case CapitalShip:
            return remove_kind<CapitalShip>(victims);
        case Turret:
            return remove_kind<Turret>(victims);
        case Missile:
            return remove_kind<Missile>(victims);
        case Mine:
            return remove_kind<Mine>(victims);
        default:
            std::unreachable();
    }
}
} // namespace ioj::sim
