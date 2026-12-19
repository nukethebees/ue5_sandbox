#include <ioj/sim/damage_queue.h>

#include <ioj/soa/storage.h>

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
        events_.reserve(
            soa::growth_capacity(required, capacity, DirectDamageEvents::capacity_block_bound));
    }
}
}
