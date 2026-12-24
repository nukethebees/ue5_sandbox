#include <ioj/memory/virtual_regions.h>

#include <ioj/memory/virtual_address_reservation.h>
#include <ioj/require.h>

#include <utility>

namespace ioj::memory {

VirtualRegions::VirtualRegions(std::byte* const base,
                               std::uint32_t const pages_per_region,
                               std::uint32_t const region_count) noexcept
    : next_{base}
    , pages_per_region_{pages_per_region}
    , remaining_{region_count} {}

VirtualRegions::VirtualRegions(VirtualRegions&& other) noexcept
    : next_{std::exchange(other.next_, nullptr)}
    , pages_per_region_{std::exchange(other.pages_per_region_, 0u)}
    , remaining_{std::exchange(other.remaining_, 0u)} {}

auto VirtualRegions::claim_next() noexcept -> VirtualRegion {
    require(remaining_ != 0, "No virtual regions remain to claim");

    VirtualRegion region{next_, pages_per_region_};
    next_ += pages_per_region_ * page_size();
    --remaining_;

    return region;
}

auto VirtualRegions::remaining() const noexcept -> std::uint32_t {
    return remaining_;
}
}
