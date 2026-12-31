#pragma once

#include <ioj/memory/page_count.h>
#include <ioj/require.h>

#include <cstddef>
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
    static constexpr PageCount pages_per_commitment{commitment_granularity / os_page_size};
    static constexpr PageCount max_capacity_pages{std::numeric_limits<PageCount>::max().value /
                                                  pages_per_commitment.value *
                                                  pages_per_commitment.value};

    constexpr VirtualRegion() noexcept
        : capacity_pages_{(1u << 30) / os_page_size} {}

    explicit constexpr VirtualRegion(PageCount const capacity) noexcept {
        require(capacity.value > 0, "Number must be positive");
        require(capacity.value <= max_capacity_pages.value, "VirtualRegion page count overflows");
        capacity_pages_ = round_up_pages(capacity);
    }
    ~VirtualRegion() noexcept;

    VirtualRegion(VirtualRegion const&) = delete;
    auto operator=(VirtualRegion const&) -> VirtualRegion& = delete;

    constexpr VirtualRegion(VirtualRegion&& other) noexcept
        : base_{std::exchange(other.base_, nullptr)}
        , capacity_pages_{other.capacity_pages_}
        , committed_pages_{std::exchange(other.committed_pages_, PageCount{})} {}
    auto operator=(VirtualRegion&& other) noexcept -> VirtualRegion&;

    auto data() const noexcept -> std::byte* { return base_; }
    auto capacity_pages() const noexcept -> PageCount { return capacity_pages_; }
    auto committed_pages() const noexcept -> PageCount { return committed_pages_; }

    [[nodiscard]] auto ensure_committed(std::size_t pages) noexcept -> bool;
    void unchecked_ensure_committed(PageCount pages) noexcept;

  private:
    static constexpr auto round_up_pages(PageCount const pages) noexcept -> PageCount {
        constexpr auto unit{pages_per_commitment.value};
        return PageCount{(1 + (pages.value - 1) / unit) * unit};
    }

    void release() noexcept;

    std::byte* base_{nullptr};
    PageCount capacity_pages_;
    PageCount committed_pages_{0};
};
}
