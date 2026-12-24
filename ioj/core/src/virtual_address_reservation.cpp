#include <ioj/memory/virtual_address_reservation.h>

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
}
