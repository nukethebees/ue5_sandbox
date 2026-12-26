#pragma once

#include <ioj/memory/bump_resource.h>
#include <ioj/sim/memory/game_memory.h>

#include <cstddef>
#include <memory_resource>

namespace ioj::sim {
// Own simulation allocators by lifetime.
class LevelMemoryManager {
  public:
    static constexpr std::size_t default_level_memory_capacity_bytes{1024 * 1024};

    explicit LevelMemoryManager(
        std::pmr::memory_resource& memory,
        std::size_t level_memory_capacity_bytes = default_level_memory_capacity_bytes);

    auto game_memory() noexcept -> GameMemory& { return game_memory_; }
    auto level_memory() noexcept -> memory::BumpResource& { return level_memory_; }

  private:
    GameMemory game_memory_;
    memory::BumpResource level_memory_;
};
}
