#include <ioj/memory/virtual_region.h>

#include <ioj/memory/page_count.h>
#include <ioj/require.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <cassert>
#include <new>
#include <utility>

namespace ioj::memory {
namespace {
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

VirtualRegion::~VirtualRegion() noexcept {
    release();
}

auto VirtualRegion::operator=(VirtualRegion&& other) noexcept -> VirtualRegion& {
    if (this != &other) {
        release();
        base_ = std::exchange(other.base_, nullptr);
        capacity_pages_ = other.capacity_pages_;
        committed_pages_ = std::exchange(other.committed_pages_, PageCount{});
    }

    return *this;
}

auto VirtualRegion::ensure_committed(std::size_t const pages) noexcept -> bool {
    if (pages <= committed_pages_.value) {
        return true;
    }

    if (pages > capacity_pages_.value) [[unlikely]] {
        return false;
    }

    unchecked_ensure_committed(PageCount{static_cast<PageCount::value_type>(pages)});
    return true;
}

void VirtualRegion::unchecked_ensure_committed(PageCount const pages) noexcept {
    assert(committed_pages_.value < pages.value);
    assert(pages.value <= capacity_pages_.value);

    auto const rounded_pages{round_up_pages(pages)};
    if (base_ == nullptr) {
        base_ = reserve_bytes_64k(capacity_pages_.value * os_page_size);
    }

    auto* const start{base_ + committed_pages_.value * os_page_size};
    auto const bytes{(rounded_pages.value - committed_pages_.value) * os_page_size};
    commit_bytes_64k(start, bytes);
    committed_pages_ = rounded_pages;
}

void VirtualRegion::release() noexcept {
    release_bytes(base_);
}
}
