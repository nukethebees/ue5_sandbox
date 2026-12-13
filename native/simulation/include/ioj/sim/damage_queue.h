#pragma once

#include <ioj/enum_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/damage_kind.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/index_span.h>

#include <cstddef>
#include <memory_resource>

namespace ioj::sim {
// Collect damage events for resolution by entity type.
class DamageQueue {
  public:
    explicit DamageQueue(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : events_{memory} {}

    auto remaining_capacity() const noexcept -> std::size_t {
        return events_.capacity() - events_.num();
    }
    void reserve_additional(std::size_t count);
    void add(EntityId recipient, Health::value_type amount, EntityId instigator) {
        events_.add(recipient, amount, instigator);
    }
    void terminate(EntityId recipient, DamageKind kind) {
        events_.add(recipient, 0, {});
        events_.view().kinds().back() = kind;
    }
    void reset() {
        events_.reset();
        spans_ = {};
    }
    void prepare(EntityTables const& tables,
                 EntityId player_id,
                 FrameMemoryResource* scratch_resource);
    auto events_for(EntityType type) const -> DirectDamageEvents::CompactConstView {
        auto const span{spans_[type]};
        return events_.const_view(span.offset, span.count);
    }
    auto all_events() const -> DirectDamageEvents const& { return events_; }
  private:
    auto filter_recipients(EntityType type,
                           IndexSpan source,
                           std::uint32_t destination,
                           EntityTables const& tables,
                           EntityId player_id) -> std::uint32_t;

    DirectDamageEvents events_;
    EnumArray<IndexSpan, EntityType> spans_{};
};
}
