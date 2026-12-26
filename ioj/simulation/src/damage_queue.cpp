#include <ioj/sim/damage_queue.h>

#include <ioj/require.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health_type.h>

#include <cstddef>
#include <cstdint>

namespace ioj::sim {
void DamageQueue::add(EntityId const recipient,
                      Health::value_type const amount,
                      EntityId const instigator) {
    auto const [events, first] = append_uninitialised(1);
    events.damaged_entities(first)[0] = recipient;
    events.damage_amounts(first)[0] = amount;
    events.instigators(first)[0] = instigator;
}

auto DamageQueue::append_uninitialised(std::size_t const count) -> DamageEventBatch {
    require(count <= DirectDamageEvents::max_size() - events_.size(),
            "Damage event storage exhausted");
    auto const rows{static_cast<std::uint32_t>(count)};
    events_.reserve(events_.size() + rows);
    auto const first{events_.unchecked_add_uninitialised(rows)};
    return {events_, first};
}
}
