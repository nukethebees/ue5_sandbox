#include <ioj/sim/memory/game_memory.h>

#include <cassert>

namespace ioj::sim {

GameMemory::GameMemory(std::pmr::memory_resource& upstream)
    : upstream_{upstream} {}

GameMemory::~GameMemory() {
    assert(live_allocation_count_ == 0);
}

auto GameMemory::do_allocate(std::size_t const bytes, std::size_t const alignment) -> void* {
    std::scoped_lock lock{mutex_};
    auto* const allocation{upstream_.allocate(bytes, alignment)};
    ++live_allocation_count_;

    return allocation;
}

void GameMemory::do_deallocate(void* const allocation,
                               std::size_t const bytes,
                               std::size_t const alignment) {
    std::scoped_lock lock{mutex_};
    upstream_.deallocate(allocation, bytes, alignment);
    --live_allocation_count_;
}

auto GameMemory::do_is_equal(std::pmr::memory_resource const& other) const noexcept -> bool {
    return this == &other;
}
}
