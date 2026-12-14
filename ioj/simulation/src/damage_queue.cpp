#include <ioj/sim/damage_queue.h>

#include <ioj/frame_array.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>
#include <ioj/soa/storage.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace ioj::sim {
void DamageQueue::reserve_additional(std::size_t const count) {
    auto const size{events_.num()};
    assert(count <= DirectDamageEvents::max_capacity - size);
    auto const required{size + static_cast<std::uint32_t>(count)};
    auto const capacity{events_.capacity()};
    if (required > capacity) {
        events_.reserve(
            soa::growth_capacity(required, capacity, DirectDamageEvents::capacity_block_bound));
    }
}

void DamageQueue::prepare(EntityTables const& tables,
                          EntityId player_id,
                          FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("DamageQueue::prepare");
    spans_ = {};
    groups_ = {};
    recipients_.clear();
    auto const events{events_.const_view()};
    auto const ids{events.damaged_entities()};
    auto const amounts{events.damage_amounts()};
    auto const count{events.num()};
    if (count == 0) {
        return;
    }

    // Limit counting storage to the ID interval hit in each type.
    EntityTypeSizes first{entity_lifetime_capacities};
    EntityTypeSizes end{};
    auto const rows{tables.rows()};
    auto const healths{tables.healths()};
    FrameArray<std::uint32_t> kept{scratch_resource};
    kept.reserve(count);
    for (std::uint32_t i{}; i < count; ++i) {
        auto const id{ids[i]};
        assert(is_entity_identity_offset(id));
        auto const type{id.entity_type()};
        auto const present{contains_entity(rows, player_id, id)};
        if (!present || amounts[i] == 0 ||
            (is_team_agent(type) && is_dead(healths[team_agent_index(id)]))) {
            continue;
        }

        kept.emplace(i);
        first[type] = std::min(first[type], id.index());
        end[type] = std::max(end[type], id.index() + 1);
    }

    EnumArray<IndexSpan, EntityType> buckets{};
    std::uint32_t size{};
    for (auto const type : EnumTraits<EntityType>::values) {
        if (end[type] != 0) {
            buckets[type] = {size, end[type] - first[type]};
            size += buckets[type].count;
        }
    }

    FrameArray<std::uint32_t> counts{scratch_resource};
    counts.set_num(size);
    auto const bucket_for{[&](EntityId id) -> std::uint32_t& {
        auto const type{id.entity_type()};
        return counts[buckets[type].offset + (id.index() - first[type])];
    }};
    for (auto const row : kept.view()) {
        ++bucket_for(ids[row]);
    }

    std::uint32_t total{};
    for (auto const type : EnumTraits<EntityType>::values) {
        auto& span{spans_[type]};
        auto& group{groups_[type]};
        span.offset = total;
        group.offset = static_cast<std::uint32_t>(recipients_.size());
        auto const bucket{buckets[type]};
        auto const limit{bucket.end()};
        for (auto i{bucket.offset}; i < limit; ++i) {
            auto& hits{counts[i]};
            if (hits != 0) {
                recipients_.push_back({span.count, hits});
                ++group.count;
                span.count += hits;
                total += hits;
                hits = total;
            }
        }
    }

    // Fill each range backwards. Simultaneous hits have no arrival order.
    FrameArray<std::uint32_t> order{scratch_resource};
    order.set_num(total);
    for (auto const row : kept.view()) {
        order[--bucket_for(ids[row])] = row;
    }
    gathered_.reset();
    gathered_.append_from(events, order.view());
    std::swap(events_, gathered_);
}
}
