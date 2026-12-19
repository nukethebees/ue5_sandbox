#pragma once

#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health_type.h>

#include <cstddef>
#include <memory_resource>

namespace ioj::sim {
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
    void reset() { events_.reset(); }
    auto all_events() const -> DirectDamageEvents const& { return events_; }

  private:
    DirectDamageEvents events_;
};
}
