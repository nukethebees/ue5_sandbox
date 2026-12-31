#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/require.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace ioj::memory {

inline constexpr std::size_t os_page_size{4096};
inline constexpr std::size_t commitment_granularity{64 * 1024};
static_assert(commitment_granularity % os_page_size == 0);

[[nodiscard]] auto reserve_bytes_64k(std::size_t bytes) noexcept -> std::byte*;
void commit_bytes_64k(std::byte* start, std::size_t bytes) noexcept;
[[nodiscard]] auto reserve_bytes_4k(std::size_t bytes) noexcept -> std::byte*;
void commit_bytes_4k(std::byte* start, std::size_t bytes) noexcept;
void release_bytes(std::byte* base) noexcept;

class VirtualRegion {
  public:
    using PageCount = std::uint32_t;
    static constexpr PageCount pages_per_commitment{commitment_granularity / os_page_size};
    static constexpr PageCount max_capacity_pages{std::numeric_limits<PageCount>::max() /
                                                  pages_per_commitment * pages_per_commitment};

    constexpr VirtualRegion() noexcept
        : capacity_pages_{static_cast<PageCount>((1u << 30) / os_page_size)} {}

    explicit constexpr VirtualRegion(Positive<PageCount> const capacity) noexcept {
        require(capacity <= max_capacity_pages, "VirtualRegion page count overflows");
        capacity_pages_ = round_up_pages(capacity);
    }
    ~VirtualRegion() noexcept;

    VirtualRegion(VirtualRegion const&) = delete;
    auto operator=(VirtualRegion const&) -> VirtualRegion& = delete;

    constexpr VirtualRegion(VirtualRegion&& other) noexcept
        : base_{std::exchange(other.base_, nullptr)}
        , capacity_pages_{other.capacity_pages_}
        , committed_pages_{std::exchange(other.committed_pages_, 0u)} {}
    auto operator=(VirtualRegion&& other) noexcept -> VirtualRegion&;

    auto data() const noexcept -> std::byte* { return base_; }
    auto capacity_pages() const noexcept -> PageCount { return capacity_pages_; }
    auto committed_pages() const noexcept -> PageCount { return committed_pages_; }

    [[nodiscard]] auto ensure_committed(std::size_t pages) noexcept -> bool;
    void unchecked_ensure_committed(PageCount pages) noexcept;

  private:
    static constexpr auto round_up_pages(PageCount const pages) noexcept -> PageCount {
        constexpr auto unit{pages_per_commitment};
        return (1 + (pages - 1) / unit) * unit;
    }

    void release() noexcept;

    std::byte* base_{nullptr};
    PageCount capacity_pages_;
    PageCount committed_pages_{0};
};
}
