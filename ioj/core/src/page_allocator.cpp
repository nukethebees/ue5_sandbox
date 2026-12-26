#include <ioj/memory/page_allocator.h>

#include <ioj/constrained_numbers.h>
#include <ioj/require.h>

namespace ioj::memory {
PageAllocator::PageAllocator() noexcept
    : region_{Positive<VirtualRegion::PageCount>{(16ull << 30) / os_page_size}} {}

auto PageAllocator::allocate_pages(std::size_t const count) noexcept -> std::byte* {
    std::lock_guard lock{mutex_};
    require(count > 0, "PageAllocator requires a positive page count");
    require(count <= region_.capacity_pages() - next_page_, "PageAllocator reservation exhausted");

    auto const end_page{next_page_ + count};
    require(region_.ensure_committed(end_page), "PageAllocator could not commit pages");

    auto* const start{region_.data() + next_page_ * os_page_size};
    next_page_ = end_page;
    return start;
}

void PageAllocator::reset() noexcept {
    next_page_ = 0;
}
}
