#pragma once

#include <cstddef>
#include <memory_resource>

namespace ioj::memory {
class PageAllocator;

// Single-owner resource. Reset every child before rewinding the shared parent.
class alignas(64) ChunkResource final : public std::pmr::memory_resource {
  public:
    explicit ChunkResource(PageAllocator& pages) noexcept;

    ChunkResource(ChunkResource const&) = delete;
    ChunkResource(ChunkResource&&) = delete;
    auto operator=(ChunkResource const&) -> ChunkResource& = delete;
    auto operator=(ChunkResource&&) -> ChunkResource& = delete;

    void reset() noexcept;

  private:
    auto do_allocate(std::size_t bytes, std::size_t alignment) noexcept -> void* override;
    void do_deallocate(void*, std::size_t, std::size_t) noexcept override {}
    auto do_is_equal(std::pmr::memory_resource const& other) const noexcept -> bool override;

    auto try_allocate(std::size_t size, std::size_t alignment) noexcept -> void*;

    PageAllocator& pages_;
    std::byte* cursor_{};
    std::byte* end_{};
};
}
