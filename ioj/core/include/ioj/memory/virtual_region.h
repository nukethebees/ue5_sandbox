#pragma once

#include <cstddef>
#include <cstdint>

namespace ioj::memory {

class VirtualRegion {
    friend class VirtualRegions;

  public:
    VirtualRegion(VirtualRegion const&) = delete;
    auto operator=(VirtualRegion const&) -> VirtualRegion& = delete;

    VirtualRegion(VirtualRegion&& other) noexcept;
    auto operator=(VirtualRegion&&) -> VirtualRegion& = delete;

    auto data() const noexcept -> std::byte*;
    auto capacity_pages() const noexcept -> std::uint32_t;
    auto committed_pages() const noexcept -> std::uint32_t;

    [[nodiscard]] auto ensure_committed(std::size_t pages) noexcept -> bool;

  private:
    VirtualRegion(std::byte* base, std::uint32_t capacity_pages) noexcept;

    std::byte* base_;
    std::uint32_t capacity_pages_;
    std::uint32_t committed_pages_{0};
};
}
