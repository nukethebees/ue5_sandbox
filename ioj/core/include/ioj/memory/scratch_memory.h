#pragma once

#include <ioj/memory/chunk_resource.h>
#include <ioj/memory/page_allocator.h>
#include <ioj/memory/virtual_array.h>

#include <cstdint>

namespace ioj::memory {
class ScratchMemory {
  public:
    explicit ScratchMemory(std::uint32_t worker_count) noexcept;

    ScratchMemory(ScratchMemory const&) = delete;
    ScratchMemory(ScratchMemory&&) = delete;
    auto operator=(ScratchMemory const&) -> ScratchMemory& = delete;
    auto operator=(ScratchMemory&&) -> ScratchMemory& = delete;

    auto coordinator() noexcept -> ChunkResource& { return children_[0]; }
    auto worker(std::uint32_t index) noexcept -> ChunkResource&;

    // All jobs must have joined and all users of the allocations must have finished.
    void reset() noexcept;

  private:
    PageAllocator pages_;
    VirtualArray<ChunkResource> children_;
};
}
