#include <ioj/sim/damage_queue.h>

#include <ioj/frame_array.h>
#include <ioj/native_soa/storage.h>
#include <ioj/sim/profiling.h>
#include <ioj/soa_permutation.h>

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace ioj::sim {
void DamageQueue::reserve_additional(std::size_t const count) {
    auto const size{events_.num()};
    assert(count <= DirectDamageEvents::max_capacity - size);
    auto const required{size + static_cast<std::uint32_t>(count)};
    auto const capacity{events_.capacity()};
    if (required > capacity) {
        events_.reserve(native_soa::growth_capacity(
            required, capacity, DirectDamageEvents::capacity_block_bound));
    }
}

void DamageQueue::prepare(EntityTables const& tables,
                          EntityId player_id,
                          FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("DamageQueue::prepare");
    spans_ = {};
    auto const count{events_.num()};
    if (count == 0) {
        return;
    }

    auto const damaged_entities{events_.const_view().damaged_entities()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const id{damaged_entities[i]};
        assert(id.is_valid());
        ++spans_[id.entity_type()].count;
    }

    EntityTypeSizes write_offsets{};
    std::uint32_t offset{};
    std::uint32_t groups{};
    auto const entity_type_count{EntityTypeSizes::size()};
    // Assign contiguous type runs and count nonempty groups before reordering damage events.
    for (std::size_t i{}; i < entity_type_count; ++i) {
        auto const type{static_cast<EntityType>(i)};
        auto& span{spans_[type]};
        span.offset = offset;
        write_offsets[type] = static_cast<std::uint32_t>(offset);
        offset += span.count;
        groups += span.count > 0 ? 1 : 0;
    }
    if (groups > 1) {
        FrameArray<std::int32_t> order{scratch_resource};
        order.set_num(count);
        for (std::uint32_t i{}; i < count; ++i) {
            auto const type{damaged_entities[i].entity_type()};
            auto const destination{static_cast<std::uint32_t>(write_offsets[type]++)};
            order[destination] = static_cast<std::int32_t>(i);
        }
        auto const events{events_.view()};
        auto const recipients{events.damaged_entities()};
        auto const amounts{events.damage_amounts()};
        auto const instigators{events.instigators()};
        auto const permutation{order.view()};
        apply_permutation(recipients, permutation);
        apply_permutation(amounts, permutation);
        apply_permutation(instigators, permutation);
        apply_permutation(events.kinds(), permutation);
    }

    std::uint32_t destination{};
    for (auto const type : EnumTraits<EntityType>::values) {
        auto const source{spans_[type]};
        auto const first{destination};
        if (source.count != 0) {
            destination = filter_recipients(type, source, destination, tables, player_id);
        }
        spans_[type] = {first, destination - first};
    }
    events_.set_num(destination);
}

auto DamageQueue::filter_recipients(EntityType type,
                                    IndexSpan source,
                                    std::uint32_t destination,
                                    EntityTables const& tables,
                                    EntityId player_id) -> std::uint32_t {
    auto const sorted_events{events_.const_view()};
    auto const sorted_entities{sorted_events.damaged_entities()};
    EntityTypeRun const run{type, sorted_entities.subspan(source.offset, source.count)};
    auto const keep{[&](std::uint32_t i, EntityId) {
        auto const row{source.offset + i};
        if (destination != row) {
            events_.copy_element(destination, sorted_events, row);
        }
        ++destination;
    }};
    if (type == EntityType::PlayerShip) {
        for (std::uint32_t i{}; i < source.count; ++i) {
            if (run.ids[i] == player_id && is_alive(tables.health(player_id))) {
                keep(i, run.ids[i]);
            }
        }
    } else if (is_hull(type)) {
        auto const health{tables.healths(type)};
        tables.for_each_present(run, [&](std::uint32_t i, EntityId id) {
            if (is_alive(health[id.index()])) {
                keep(i, id);
            }
        });
    } else {
        tables.for_each_present(run, keep);
    }
    return destination;
}
}
