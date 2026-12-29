#pragma once

#include <ioj/memory/memory_resource.h>

#include <cstddef>

namespace ioj::memory {
class PageAllocator;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
// Single-owner resource. Reset every child before rewinding the shared parent.
class alignas(64) ChunkResource final : public MemoryResource {
  public:
    explicit ChunkResource(PageAllocator& pages) noexcept;

    ChunkResource(ChunkResource const&) = delete;
    ChunkResource(ChunkResource&&) = delete;
    auto operator=(ChunkResource const&) -> ChunkResource& = delete;
    auto operator=(ChunkResource&&) -> ChunkResource& = delete;

    void reset() noexcept;

    [[nodiscard]] auto allocate(std::size_t bytes, std::size_t alignment) noexcept
        -> void* override;
    void deallocate(void*, std::size_t, std::size_t) noexcept override {}

  private:
    auto try_allocate(std::size_t size, std::size_t alignment) noexcept -> void*;

    PageAllocator& pages_;
    std::byte* cursor_{};
    std::byte* end_{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
