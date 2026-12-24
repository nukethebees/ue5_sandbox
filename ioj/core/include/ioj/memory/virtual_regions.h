#pragma once

#include <ioj/memory/virtual_region.h>

#include <cstddef>
#include <cstdint>

namespace ioj::memory {

class VirtualRegions {
    friend class VirtualAddressReservation;

  public:
    VirtualRegions(VirtualRegions const&) = delete;
    auto operator=(VirtualRegions const&) -> VirtualRegions& = delete;

    VirtualRegions(VirtualRegions&& other) noexcept;
    auto operator=(VirtualRegions&&) -> VirtualRegions& = delete;

    auto claim_next() noexcept -> VirtualRegion;
    auto remaining() const noexcept -> std::uint32_t;

  private:
    VirtualRegions(std::byte* base,
                   std::uint32_t pages_per_region,
                   std::uint32_t region_count) noexcept;

    std::byte* next_;
    std::uint32_t pages_per_region_;
    std::uint32_t remaining_;
};
}
