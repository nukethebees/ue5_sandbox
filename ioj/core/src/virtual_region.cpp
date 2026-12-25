#include <ioj/memory/virtual_region.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <cassert>
#include <new>
#include <utility>

namespace ioj::memory {

VirtualRegion::VirtualRegion() noexcept
    : capacity_pages_{static_cast<PageCount>((1u << 30) / os_page_size)} {}

VirtualRegion::VirtualRegion(Positive<PageCount> const capacity) noexcept
    : capacity_pages_{capacity} {}

VirtualRegion::~VirtualRegion() noexcept {
    release();
}

VirtualRegion::VirtualRegion(VirtualRegion&& other) noexcept
    : base_{std::exchange(other.base_, nullptr)}
    , capacity_pages_{other.capacity_pages_}
    , committed_pages_{std::exchange(other.committed_pages_, 0u)} {}

auto VirtualRegion::operator=(VirtualRegion&& other) noexcept -> VirtualRegion& {
    if (this != &other) {
        release();
        base_ = std::exchange(other.base_, nullptr);
        capacity_pages_ = other.capacity_pages_;
        committed_pages_ = std::exchange(other.committed_pages_, 0u);
    }

    return *this;
}

auto VirtualRegion::ensure_committed(std::size_t const pages) noexcept -> bool {
    if (pages <= committed_pages_) {
        return true;
    }

    if (pages > capacity_pages_) [[unlikely]] {
        return false;
    }

    return unchecked_ensure_committed(static_cast<PageCount>(pages));
}

auto VirtualRegion::unchecked_ensure_committed(PageCount const pages) noexcept -> bool {
    assert(committed_pages_ < pages);
    assert(pages <= capacity_pages_);

    if (base_ == nullptr) {
        auto const reserved_bytes{capacity_pages_ * os_page_size};
        auto* const reservation{VirtualAlloc(nullptr, reserved_bytes, MEM_RESERVE, PAGE_NOACCESS)};
        if (reservation == nullptr) [[unlikely]] {
            return false;
        }

        // Start the array lifetime without touching uncommitted pages.
        base_ = ::new (reservation) std::byte[reserved_bytes];
    }

    auto* const start{base_ + committed_pages_ * os_page_size};
    auto const bytes{(pages - committed_pages_) * os_page_size};
    if (VirtualAlloc(start, bytes, MEM_COMMIT, PAGE_READWRITE) == nullptr) [[unlikely]] {
        return false;
    }

    committed_pages_ = pages;
    return true;
}

void VirtualRegion::release() noexcept {
    if (base_ != nullptr) {
        VirtualFree(base_, 0, MEM_RELEASE);
    }
}
}
