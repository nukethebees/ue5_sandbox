#include <ioj/sim/entities/entity_tables.h>

#include <ioj/parallel_for.h>
#include <ioj/quaternion.h>
#include <ioj/sim/entities/entity_ledger.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <utility>

namespace ioj::sim {
EntityTables::EntityTables(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
    : executors_{memory}
    , ids_to_dense_row_indices_(entity_identity_capacity, missing_row, &memory)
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

void EntityTables::append(EntityType type, std::uint32_t first_index, std::uint32_t count) {
    assert(is_moving(type) || is_stationary(type));
    assert(count > 0);
    assert(first_index < entity_lifetime_capacities[type]);
    assert(count <= entity_lifetime_capacities[type] - first_index);

    auto next_row{is_moving(type) ? motion_.append(type, count)
                                  : stationary_locations_.append(type, count)};

    if (is_turning(type)) {
        turning_orientations_.append(type, count);
    } else if (is_fixed_orientation(type)) {
        fixed_orientations_.append(type, count);
    }

    ids_by_row_.append(type, count);
    auto const dense{ids_by_row_.view(type).entity_ids()};
    auto const offset{entity_identity_offsets[type]};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const index{first_index + i};
        auto const id{EntityId{index, type}};
        auto& row{ids_to_dense_row_indices_[offset + index]};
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
    std::unordered_set<EntityId> seen{};
    seen.reserve(victims.size());

    for (auto const id : victims) {
        if (id.entity_type() != type || !is_entity_identity_offset(id)) {
            return false;
        }
        auto const row{lookup[id.index()]};
        if (row >= dense.size() || dense[row] != id) {
            return false;
        }

        auto const insertion{seen.insert(id)};
        if (!insertion.second) {
            return false;
        }
    }
    return true;
}

template <EntityType Type>
void EntityTables::remove_kind(std::span<EntityId const> victims) {
    auto dense{ids_by_row_.view(Type).entity_ids()};
    auto lookup{std::span{ids_to_dense_row_indices_}.subspan(entity_identity_offsets[Type],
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
void EntityTables::update_orientations() {
    auto const rows{turning_orientations_.view(EntityType::Fighter)};
    auto const current{rows.view_current()};
    auto const desired{rows.view_desired()};
    auto const fractions{rows.fractions()};
    parallel_for(rows.num(), [=](std::uint32_t first, std::uint32_t end) {
        for (auto i{first}; i < end; ++i) {
            auto const a{current[i]};
            auto const b{desired[i]};
            if (a == b) {
                continue;
            }

            auto const product{dot(a, b)};
            auto const cosine{std::abs(product)};
            auto left{1.f - fractions[i]};
            auto right{fractions[i]};
            if (cosine < 0.9995f) {
                auto const angle{std::acos(cosine)};
                left = std::sin(left * angle);
                right = std::sin(right * angle);
            }
            right = std::copysign(right, product);
            current.set(i,
                        normalized(Quaternion4f{a.x() * left + b.x() * right,
                                                a.y() * left + b.y() * right,
                                                a.z() * left + b.z() * right,
                                                a.w() * left + b.w() * right}));
        }
    });
}

void EntityTables::integrate_motion(float dt) {
    for (auto const type : entity_type_moving_values) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        auto const rows{motion_.view(type)};
        if (rows.is_empty()) {
            continue;
        }

        auto const positions{rows.view_locations()};
        auto const velocities{rows.view_velocities()};
        auto const position_xs{positions.xs()};
        auto const position_ys{positions.ys()};
        auto const position_zs{positions.zs()};
        auto const velocity_xs{velocities.xs()};
        auto const velocity_ys{velocities.ys()};
        auto const velocity_zs{velocities.zs()};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        auto const count{rows.num()};
        auto const advance{[=](auto p, auto v) {
            for (std::uint32_t i{}; i < count; ++i) {
                p[i] += v[i] * dt;
            }
        }};
        advance(position_xs, velocity_xs);
        advance(position_ys, velocity_ys);
        advance(position_zs, velocity_zs);
    }
}
} // namespace ioj::sim
