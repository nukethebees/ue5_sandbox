#pragma once

#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health_type.h>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace ioj::sim {
struct DamageEventBatch {
    DirectDamageEvents& events;
    std::uint32_t first;
};

class DamageQueue {
  public:
    void add(EntityId recipient, Health::value_type amount, EntityId instigator);
    auto append_uninitialised(std::size_t count) -> DamageEventBatch;
    void reset() { events_.reset(); }
    auto all_events() const -> DirectDamageEvents const& { return events_; }

  private:
    DirectDamageEvents events_{std::numeric_limits<std::uint32_t>::max()};
};
}
