#pragma once

#include <ioj/enum_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/damage_batch.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/index_span.h>

#include <cstddef>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
// Collect damage events for resolution by entity type.
class DamageQueue {
  public:
    explicit DamageQueue(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : events_{memory}
        , gathered_{memory}
        , recipients_{&memory} {}

    auto remaining_capacity() const noexcept -> std::size_t {
        return events_.capacity() - events_.num();
    }
    void reserve_additional(std::size_t count);
    void add(EntityId recipient, Health::value_type amount, EntityId instigator) {
        events_.add(recipient, amount, instigator);
    }
    void reset() {
        events_.reset();
        recipients_.clear();
        spans_ = {};
        groups_ = {};
    }
    void prepare(EntityTables const& tables,
                 EntityId player_id,
                 FrameMemoryResource* scratch_resource);
    auto events_for(EntityType type) const -> DamageBatch {
        auto const span{spans_[type]};
        auto const group{groups_[type]};
        return {events_.const_view(span.offset, span.count),
                std::span{recipients_}.subspan(group.offset, group.count)};
    }
    auto all_events() const -> DirectDamageEvents const& { return events_; }

  private:
    DirectDamageEvents events_;
    DirectDamageEvents gathered_;
    std::pmr::vector<IndexSpan> recipients_;
    EnumArray<IndexSpan, EntityType> spans_{};
    EnumArray<IndexSpan, EntityType> groups_{};
};
}
