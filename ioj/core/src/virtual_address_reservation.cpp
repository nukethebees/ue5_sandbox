#include <ioj/memory/virtual_address_reservation.h>

#include <ioj/require.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <limits>

namespace ioj::memory {

auto page_size() noexcept -> std::size_t {
    static auto const page_bytes{[]() noexcept -> std::size_t {
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        return info.dwPageSize;
    }()};
    return page_bytes;
}

VirtualAddressReservation::~VirtualAddressReservation() noexcept {
    if (base_ != nullptr) {
        VirtualFree(base_, 0, MEM_RELEASE);
    }
}

auto VirtualAddressReservation::initialise(PageCount const page_count) noexcept -> InitResult {
    if (base_ != nullptr) {
        return InitResult::AlreadyInitialised;
    }

    if (page_count == 0) {
        return InitResult::Failure;
    }

    auto const page_bytes{page_size()};
    if (page_count > std::numeric_limits<std::size_t>::max() / page_bytes) {
        return InitResult::Failure;
    }

    auto const bytes{page_count * page_bytes};
    auto* const base{
        static_cast<std::byte*>(VirtualAlloc(nullptr, bytes, MEM_RESERVE, PAGE_NOACCESS))};
    if (base == nullptr) {
        return InitResult::Failure;
    }

    base_ = base;
    reserved_pages_ = page_count;

    return InitResult::Success;
}

auto VirtualAddressReservation::request_regions(PageCount const pages_per_region,
                                                std::uint32_t const region_count) noexcept
    -> VirtualRegions {
    require(base_ != nullptr, "Virtual address reservation must be initialised");
    require(pages_per_region != 0, "A virtual region must contain at least one page");
    require(region_count != 0, "At least one virtual region must be requested");
    require(pages_per_region <= std::numeric_limits<VirtualRegions::PageCount>::max(),
            "Virtual region page count exceeds uint32_t");

    auto const remaining_pages{reserved_pages_ - assigned_pages_};
    require(pages_per_region <= remaining_pages / region_count,
            "Insufficient unassigned pages in virtual address reservation");

    auto const total_pages{pages_per_region * region_count};
    auto* const start{base_ + assigned_pages_ * page_size()};
    VirtualRegions regions{
        start, static_cast<VirtualRegions::PageCount>(pages_per_region), region_count};
    assigned_pages_ += total_pages;

    return regions;
}
}
