#pragma once

#include <ioj/memory/allocation.h>

#include <cstddef>
#include <memory_resource>

namespace ioj::memory {

class BumpResource final : public std::pmr::memory_resource {
  public:
    static constexpr std::size_t default_capacity_bytes{std::size_t{1} << 30};
    static constexpr std::size_t backing_alignment{64};

    BumpResource(std::size_t capacity_bytes, std::pmr::memory_resource& upstream);
    ~BumpResource() override;

    BumpResource(BumpResource const&) = delete;
    BumpResource(BumpResource&&) = delete;
    auto operator=(BumpResource const&) -> BumpResource& = delete;
    auto operator=(BumpResource&&) -> BumpResource& = delete;

    // Destroy all consumers before rewinding the buffer or destroying this resource.
    void reset() noexcept { offset_ = 0; }
    auto capacity_bytes() const noexcept -> std::size_t { return buffer_.size_bytes; }
    auto used_bytes() const noexcept -> std::size_t { return offset_; }

  private:
    auto do_allocate(std::size_t bytes, std::size_t alignment) -> void* override;
    void do_deallocate(void* allocation, std::size_t bytes, std::size_t alignment) override;
    auto do_is_equal(std::pmr::memory_resource const& other) const noexcept -> bool override;

    std::pmr::memory_resource& upstream_;
    Allocation buffer_;
    std::size_t offset_{};
};

// Declare before the objects that use the arena so they are destroyed first.
class BumpResourceScope {
  public:
    explicit BumpResourceScope(BumpResource& resource)
        : resource_{resource} {}
    ~BumpResourceScope() { resource_.reset(); }

    BumpResourceScope(BumpResourceScope const&) = delete;
    auto operator=(BumpResourceScope const&) -> BumpResourceScope& = delete;

  private:
    BumpResource& resource_;
};
}
