#pragma once

#include <ioj/constrained_numbers.h>

#include <cstddef>
#include <cstdint>

namespace ioj::memory {

namespace detail {
auto query_page_size() noexcept -> std::size_t;
}

[[nodiscard]] inline auto page_size() noexcept -> std::size_t {
    static auto const value{detail::query_page_size()};
    return value;
}

class VirtualRegion {
  public:
    using PageCount = std::uint32_t;

    VirtualRegion() noexcept;
    explicit VirtualRegion(Positive<PageCount> capacity) noexcept;
    ~VirtualRegion() noexcept;

    VirtualRegion(VirtualRegion const&) = delete;
    auto operator=(VirtualRegion const&) -> VirtualRegion& = delete;

    VirtualRegion(VirtualRegion&& other) noexcept;
    auto operator=(VirtualRegion&& other) noexcept -> VirtualRegion&;

    auto data() const noexcept -> std::byte* { return base_; }
    auto capacity_pages() const noexcept -> PageCount { return capacity_pages_; }
    auto committed_pages() const noexcept -> PageCount { return committed_pages_; }

    [[nodiscard]] auto ensure_committed(std::size_t pages) noexcept -> bool;

  private:
    void release() noexcept;

    std::byte* base_{nullptr};
    PageCount capacity_pages_;
    PageCount committed_pages_{0};
};
}
