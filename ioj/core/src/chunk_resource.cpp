#include <ioj/memory/chunk_resource.h>

#include <ioj/memory/page_allocator.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/require.h>

#include <algorithm>
#include <bit>
#include <cassert>
#include <limits>
#include <memory>

namespace ioj::memory {
ChunkResource::ChunkResource(PageAllocator& pages) noexcept
    : pages_{pages} {}

void ChunkResource::reset() noexcept {
    cursor_ = nullptr;
    end_ = nullptr;
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
auto ChunkResource::allocate(std::size_t const bytes, std::size_t const alignment) noexcept
    -> void* {
    assert(std::has_single_bit(alignment));

    auto const size{std::max<std::size_t>(bytes, 1)};
    if (auto* const allocation{try_allocate(size, alignment)}) {
        return allocation;
    }

    // A fresh run starts on a page boundary, even for over-aligned requests.
    auto const padding{alignment > os_page_size ? alignment - os_page_size : 0};
    assert(size <= std::numeric_limits<std::size_t>::max() - padding);

    constexpr std::size_t preferred_pages{(1u << 20) / os_page_size};
    auto const required_pages{1 + (size + padding - 1) / os_page_size};
    auto const count{std::max(preferred_pages, required_pages)};
    cursor_ = pages_.allocate_pages(count);
    end_ = cursor_ + count * os_page_size;

    auto* const allocation{try_allocate(size, alignment)};
    require(allocation != nullptr, "ChunkResource allocation does not fit in a fresh chunk");
    return allocation;
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto ChunkResource::try_allocate(std::size_t const size, std::size_t const alignment) noexcept
    -> void* {
    if (cursor_ == end_) {
        return nullptr;
    }

    auto* start{static_cast<void*>(cursor_)};
    auto available{static_cast<std::size_t>(end_ - cursor_)};
    if (std::align(alignment, size, start, available) == nullptr) {
        return nullptr;
    }

    cursor_ = static_cast<std::byte*>(start) + size;
    return start;
}
}
