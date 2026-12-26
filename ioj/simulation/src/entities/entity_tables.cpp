#include <ioj/sim/entities/entity_tables.h>

#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/parallel_for.h>
#include <ioj/quaternion.h>
#include <ioj/sim/entities/entity_ledger.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <span>

namespace ioj::sim {
EntityTables::EntityTables(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
    : executors_{memory}
    , ids_to_dense_row_indices_(entity_identity_capacity, missing_row, &memory)
    , motion_{make_enum_array<EntityType>([] { return MotionColumns{0}; })}
    , stationary_locations_{make_enum_array<EntityType>(
          [] { return StationaryLocationsColumns{0}; })}
    , turning_orientations_{make_enum_array<EntityType>(
          [] { return TurningOrientationsColumns{0}; })}
    , fixed_orientations_{make_enum_array<EntityType>([] { return FixedOrientationsColumns{0}; })}
    , ids_by_row_{make_enum_array<EntityType>([] { return EntityIdColumns{0}; })} {
    auto const capacities{concurrent_capacities(limits)};
    for (auto const type : EnumTraits<EntityType>::values) {
        ids_by_row_[type] = EntityIdColumns{capacities[type]};
        if (is_moving(type)) {
            motion_[type] = MotionColumns{capacities[type]};
        } else {
            stationary_locations_[type] = StationaryLocationsColumns{capacities[type]};
        }

        if (is_turning(type)) {
            turning_orientations_[type] = TurningOrientationsColumns{capacities[type]};
        } else if (is_fixed_orientation(type)) {
            fixed_orientations_[type] = FixedOrientationsColumns{capacities[type]};
        }
    }
}

auto EntityTables::available(EntityType type, EntityLedger const& ledger) const -> std::uint32_t {
    auto const& ids{ids_by_row_[type]};
    auto const slots{ids.max_size() - ids.size()};
    return std::min(slots, entity_lifetime_capacities[type] - ledger.issued_counts()[type]);
}

void EntityTables::append(EntityType type, std::uint32_t first_index, std::uint32_t count) {
    assert(!is_health_bearing(type));
    append_spatial(type, first_index, count);
}

void EntityTables::append(EntityType type,
                          std::uint32_t first_index,
                          std::span<Health const> healths) {
    assert(healths_.size(type) == first_index);
    healths_.append(type, healths);
    append_spatial(type, first_index, static_cast<std::uint32_t>(healths.size()));
}

void EntityTables::append(EntityType type,
                          std::uint32_t first_index,
                          std::uint32_t count,
                          Health health) {
    assert(healths_.size(type) == first_index);
    healths_.append(type, count, health);
    append_spatial(type, first_index, count);
}

void EntityTables::append_spatial(EntityType type, std::uint32_t first_index, std::uint32_t count) {
    assert(count > 0);
    assert(first_index < entity_lifetime_capacities[type]);
    assert(count <= entity_lifetime_capacities[type] - first_index);

    auto& ids{ids_by_row_[type]};
    auto const size{ids.size()};
    assert(count <= ids.max_size() - size);

    auto const required{size + count};
    auto const append_uninitialised{[=](auto& columns) {
        assert(columns.size() == size);
        columns.reserve(required);
        columns.unchecked_add_uninitialised(count);
    }};
    if (is_moving(type)) {
        append_uninitialised(motion_[type]);
    } else {
        append_uninitialised(stationary_locations_[type]);
    }

    if (is_turning(type)) {
        append_uninitialised(turning_orientations_[type]);
    } else if (is_fixed_orientation(type)) {
        append_uninitialised(fixed_orientations_[type]);
    }

    ids.reserve(required);
    auto const first_row{ids.unchecked_add_uninitialised(count)};
    auto const batch{ids.entity_ids(first_row)};
    auto const offset{entity_identity_offsets[type]};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const index{first_index + i};
        auto& row{ids_to_dense_row_indices_[offset + index]};
        assert(row == missing_row);
        batch[i] = EntityId{index, type};
        row = first_row + i;
    }
}

void EntityTables::remove(std::span<EntityId const> victims) {
    if (victims.empty()) {
        return;
    }

    assert(victims.front().is_valid());
    auto const type{victims.front().entity_type()};
    auto dense{ids(type)};
    auto lookup{std::span{ids_to_dense_row_indices_}.subspan(entity_identity_offsets[type],
                                                             entity_lifetime_capacities[type])};

    for (auto const id : victims) {
        assert(id.entity_type() == type);
        assert(is_entity_identity_offset(id));

        auto const row{lookup[id.index()]};
        assert(row < dense.size());
        assert(dense[row] == id);

        auto const moved{dense.back()};
        ids_by_row_[type].unchecked_remove_at_swap(row);
        if (is_moving(type)) {
            motion_[type].unchecked_remove_at_swap(row);
        } else {
            stationary_locations_[type].unchecked_remove_at_swap(row);
        }

        if (is_turning(type)) {
            turning_orientations_[type].unchecked_remove_at_swap(row);
        } else if (is_fixed_orientation(type)) {
            fixed_orientations_[type].unchecked_remove_at_swap(row);
        }

        if (moved != id) {
            lookup[moved.index()] = row;
        }

        lookup[id.index()] = missing_row;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        dense = dense.first(dense.size() - 1);
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    }
}

void EntityTables::update_orientations() {
    auto const rows{turning(EntityType::Fighter)};
    auto const current{rows.current()};
    auto const desired{rows.desired()};
    auto const fractions{rows.fractions()};

    parallel_for(rows.size(), [=](std::uint32_t first, std::uint32_t end) {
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
            auto const result{normalized(Quaternion4f{a.x() * left + b.x() * right,
                                                      a.y() * left + b.y() * right,
                                                      a.z() * left + b.z() * right,
                                                      a.w() * left + b.w() * right})};
            current.set(i, result);
        }
    });
}

void EntityTables::integrate_motion(float dt) {
    for (auto const type : {EntityType::Fighter, EntityType::Missile}) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        auto const rows{motion(type)};
        if (rows.size() == 0) {
            continue;
        }

        auto const positions{rows.locations()};
        auto const velocities{rows.velocities()};
        auto const position_xs{positions.xs()};
        auto const position_ys{positions.ys()};
        auto const position_zs{positions.zs()};
        auto const velocity_xs{velocities.xs()};
        auto const velocity_ys{velocities.ys()};
        auto const velocity_zs{velocities.zs()};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        auto const count{rows.size()};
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
