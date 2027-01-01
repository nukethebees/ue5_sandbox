#pragma once

#include <ioj/memory/virtual_region.h>
#include <ioj/mutex.h>

#include <cstddef>

namespace ioj::memory {
class PageAllocator {
  public:
    PageAllocator() noexcept;

    PageAllocator(PageAllocator const&) = delete;
    PageAllocator(PageAllocator&&) = delete;
    auto operator=(PageAllocator const&) -> PageAllocator& = delete;
    auto operator=(PageAllocator&&) -> PageAllocator& = delete;

    [[nodiscard]] auto allocate_pages(std::size_t count) noexcept -> std::byte*;

    // Requires exclusive access after all users of the claimed pages have finished.
    void reset() noexcept;

  private:
    VirtualRegion region_;
    std::size_t next_page_{};
    Mutex mutex_;
};
}
