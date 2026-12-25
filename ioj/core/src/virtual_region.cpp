#include <ioj/memory/virtual_region.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <new>
#include <utility>

namespace ioj::memory {

auto page_size() noexcept -> std::size_t {
    static auto const page_bytes{[]() noexcept -> std::size_t {
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        return info.dwPageSize;
    }()};
    return page_bytes;
}

VirtualRegion::VirtualRegion() noexcept
    : capacity_pages_{static_cast<PageCount>((1u << 30) / page_size())} {}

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

auto VirtualRegion::data() const noexcept -> std::byte* {
    return base_;
}

auto VirtualRegion::capacity_pages() const noexcept -> PageCount {
    return capacity_pages_;
}

auto VirtualRegion::committed_pages() const noexcept -> PageCount {
    return committed_pages_;
}

auto VirtualRegion::ensure_committed(std::size_t const pages) noexcept -> bool {
    if (pages <= committed_pages_) {
        return true;
    }

    if (pages > capacity_pages_) {
        return false;
    }

    auto const page_bytes{page_size()};
    if (base_ == nullptr) {
        auto const reserved_bytes{capacity_pages_ * page_bytes};
        auto* const reservation{VirtualAlloc(nullptr, reserved_bytes, MEM_RESERVE, PAGE_NOACCESS)};
        if (reservation == nullptr) {
            return false;
        }

        // Start the array lifetime without touching uncommitted pages.
        base_ = ::new (reservation) std::byte[reserved_bytes];
    }

    auto* const start{base_ + committed_pages_ * page_bytes};
    auto const bytes{(pages - committed_pages_) * page_bytes};
    if (VirtualAlloc(start, bytes, MEM_COMMIT, PAGE_READWRITE) == nullptr) {
        return false;
    }

    committed_pages_ = static_cast<PageCount>(pages);
    return true;
}

void VirtualRegion::release() noexcept {
    if (base_ != nullptr) {
        VirtualFree(base_, 0, MEM_RELEASE);
    }
}
}
