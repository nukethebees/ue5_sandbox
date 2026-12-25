#include <ioj/sim/damage_queue.h>

#include <ioj/require.h>

#include <cstddef>
#include <cstdint>

namespace ioj::sim {
auto DamageQueue::append_uninitialised(std::size_t const count) -> DirectDamageEvents::View<false> {
    require(count <= events_.max_size() - events_.size(), "Damage event storage exhausted");
    auto const rows{static_cast<std::uint32_t>(count)};
    events_.reserve(events_.size() + rows);
    return events_.unchecked_add_uninitialised(rows);
}
}
