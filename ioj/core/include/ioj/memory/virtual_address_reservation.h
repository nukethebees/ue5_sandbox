#pragma once

#include <ioj/memory/virtual_regions.h>

#include <cstddef>
#include <cstdint>

namespace ioj::memory {

[[nodiscard]] auto page_size() noexcept -> std::size_t;

class VirtualAddressReservation {
  public:
    using PageCount = std::size_t;

    enum class InitResult : std::uint8_t {
        Success,
        AlreadyInitialised,
        Failure,
    };

    VirtualAddressReservation() noexcept = default;
    ~VirtualAddressReservation() noexcept;

    VirtualAddressReservation(VirtualAddressReservation const&) = delete;
    VirtualAddressReservation(VirtualAddressReservation&&) = delete;
    auto operator=(VirtualAddressReservation const&) -> VirtualAddressReservation& = delete;
    auto operator=(VirtualAddressReservation&&) -> VirtualAddressReservation& = delete;

    [[nodiscard]] auto initialise(PageCount page_count) noexcept -> InitResult;
    [[nodiscard]] auto capacity_pages() const noexcept -> PageCount { return reserved_pages_; }

    [[nodiscard]] auto request_regions(PageCount pages_per_region,
                                       std::uint32_t region_count) noexcept -> VirtualRegions;

  private:
    std::byte* base_{nullptr};
    PageCount reserved_pages_{0};
    PageCount assigned_pages_{0};
};
}
