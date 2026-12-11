#pragma once

#include <ioj/enum_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/index_span.h>

#include <cstddef>
#include <memory_resource>

namespace ioj {
class TeamRelationships;
}

namespace ioj::sim {
class EntityLedger;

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
    void reset() {
        events_.reset();
        spans_ = {};
    }
    void prepare(EntityLookupTables const& indexes, FrameMemoryResource* const scratch_resource);
    auto events_for(EntityType type) const -> DirectDamageEvents::CompactConstView {
        auto const span{spans_[type]};
        return events_.const_view(span.offset, span.count);
    }
    auto all_events() const -> DirectDamageEvents const& { return events_; }
  private:
    DirectDamageEvents events_;
    EnumArray<IndexSpan, EntityType> spans_{};
};

struct DamageResolution {
    auto apply(EntityId victim,
               EntityId instigator,
               Health current,
               Health maximum,
               Health::value_type requested) const -> Health;

    DamageQueue const& queue;
    EntityLedger& ledger;
    TeamRelationships const& relationships;
};
}
