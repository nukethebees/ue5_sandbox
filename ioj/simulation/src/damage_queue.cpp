#include <ioj/sim/damage_queue.h>

#include <ioj/require.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health_type.h>

#include <cstddef>
#include <cstdint>

namespace ioj::sim {
void DamageQueue::add(EntityId const recipient,
                      Health::value_type const amount,
                      EntityId const instigator) {
    auto const hit{append_uninitialised(1)};
    hit.damaged_entities()[0] = recipient;
    hit.damage_amounts()[0] = amount;
    hit.instigators()[0] = instigator;
}

auto DamageQueue::append_uninitialised(std::size_t const count) -> DirectDamageEvents::View<false> {
    require(count <= events_.max_size() - events_.size(), "Damage event storage exhausted");
    auto const rows{static_cast<std::uint32_t>(count)};
    events_.reserve(events_.size() + rows);
    auto const first{events_.unchecked_add_uninitialised(rows)};
    return events_.slice(first, rows);
}
}
