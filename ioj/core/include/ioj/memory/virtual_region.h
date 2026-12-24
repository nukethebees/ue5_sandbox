#pragma once

#include <cstddef>
#include <cstdint>

namespace ioj::memory {

class VirtualRegion {
    friend class VirtualRegions;

  public:
    using PageCount = std::uint32_t;

    VirtualRegion(VirtualRegion const&) = delete;
    auto operator=(VirtualRegion const&) -> VirtualRegion& = delete;

    VirtualRegion(VirtualRegion&& other) noexcept;
    auto operator=(VirtualRegion&&) -> VirtualRegion& = delete;

    auto data() const noexcept -> std::byte*;
    auto capacity_pages() const noexcept -> PageCount;
    auto committed_pages() const noexcept -> PageCount;

    [[nodiscard]] auto ensure_committed(std::size_t pages) noexcept -> bool;

  private:
    VirtualRegion(std::byte* base, PageCount capacity_pages) noexcept;

    std::byte* base_;
    PageCount capacity_pages_;
    PageCount committed_pages_{0};
};
}
