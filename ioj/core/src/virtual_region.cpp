#include <ioj/memory/virtual_region.h>

#include <ioj/memory/virtual_address_reservation.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <utility>

namespace ioj::memory {

VirtualRegion::VirtualRegion(std::byte* const base, std::uint32_t const capacity_pages) noexcept
    : base_{base}
    , capacity_pages_{capacity_pages} {}

VirtualRegion::VirtualRegion(VirtualRegion&& other) noexcept
    : base_{std::exchange(other.base_, nullptr)}
    , capacity_pages_{std::exchange(other.capacity_pages_, 0u)}
    , committed_pages_{std::exchange(other.committed_pages_, 0u)} {}

auto VirtualRegion::data() const noexcept -> std::byte* {
    return base_;
}

auto VirtualRegion::capacity_pages() const noexcept -> std::uint32_t {
    return capacity_pages_;
}

auto VirtualRegion::committed_pages() const noexcept -> std::uint32_t {
    return committed_pages_;
}

auto VirtualRegion::ensure_committed(std::size_t const pages) noexcept -> bool {
    if (base_ == nullptr || pages > capacity_pages_) {
        return false;
    }

    if (pages <= committed_pages_) {
        return true;
    }

    auto const page_bytes{page_size()};
    auto* const start{base_ + committed_pages_ * page_bytes};
    auto const bytes{(pages - committed_pages_) * page_bytes};
    if (VirtualAlloc(start, bytes, MEM_COMMIT, PAGE_READWRITE) == nullptr) {
        return false;
    }

    committed_pages_ = static_cast<std::uint32_t>(pages);
    return true;
}
}
