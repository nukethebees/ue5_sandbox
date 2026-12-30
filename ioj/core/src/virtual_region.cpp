#include <ioj/memory/virtual_region.h>

#include <ioj/require.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <cassert>
#include <new>
#include <utility>

namespace ioj::memory {
namespace {
auto round_up_pages(VirtualRegion::PageCount const pages) noexcept -> VirtualRegion::PageCount {
    constexpr auto unit{VirtualRegion::pages_per_commitment};
    return (1 + (pages - 1) / unit) * unit;
}

auto reserve_with_flags(std::size_t const bytes, ULONG const flags) noexcept -> std::byte* {
    auto* const reservation{
        VirtualAlloc2(nullptr, nullptr, bytes, MEM_RESERVE | flags, PAGE_NOACCESS, nullptr, 0)};
    require(reservation != nullptr, "Virtual memory reservation failed");

    // Start the array lifetime without touching uncommitted pages.
    return ::new (reservation) std::byte[bytes];
}

void
    commit_with_flags(std::byte* const start, std::size_t const bytes, ULONG const flags) noexcept {
    auto* const committed{
        VirtualAlloc2(nullptr, start, bytes, MEM_COMMIT | flags, PAGE_READWRITE, nullptr, 0)};
    require(committed != nullptr, "Virtual memory commitment failed");
}
}

auto reserve_bytes_64k(std::size_t const bytes) noexcept -> std::byte* {
    return reserve_with_flags(bytes, MEM_64K_PAGES);
}

void commit_bytes_64k(std::byte* const start, std::size_t const bytes) noexcept {
    commit_with_flags(start, bytes, MEM_64K_PAGES);
}

auto reserve_bytes_4k(std::size_t const bytes) noexcept -> std::byte* {
    return reserve_with_flags(bytes, 0);
}

void commit_bytes_4k(std::byte* const start, std::size_t const bytes) noexcept {
    commit_with_flags(start, bytes, 0);
}

void release_bytes(std::byte* const base) noexcept {
    if (base != nullptr) {
        VirtualFree(base, 0, MEM_RELEASE);
    }
}

VirtualRegion::VirtualRegion() noexcept
    : capacity_pages_{static_cast<PageCount>((1u << 30) / os_page_size)} {}

VirtualRegion::VirtualRegion(Positive<PageCount> const capacity) noexcept {
    require(capacity <= max_capacity_pages, "VirtualRegion page count overflows");
    capacity_pages_ = round_up_pages(capacity);
}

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

    unchecked_ensure_committed(static_cast<PageCount>(pages));
    return true;
}

void VirtualRegion::unchecked_ensure_committed(PageCount const pages) noexcept {
    assert(committed_pages_ < pages);
    assert(pages <= capacity_pages_);

    auto const rounded_pages{round_up_pages(pages)};
    if (base_ == nullptr) {
        base_ = reserve_bytes_64k(capacity_pages_ * os_page_size);
    }

    auto* const start{base_ + committed_pages_ * os_page_size};
    auto const bytes{(rounded_pages - committed_pages_) * os_page_size};
    commit_bytes_64k(start, bytes);
    committed_pages_ = rounded_pages;
}

void VirtualRegion::release() noexcept {
    release_bytes(base_);
}
}
