#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/require.h>

#include <cassert>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>

namespace ioj::memory {

// T must have alignment no greater than the system page size.
template <typename T>
class VirtualArray {
  public:
    VirtualArray() noexcept = default;
    explicit VirtualArray(Positive<std::size_t> const capacity) noexcept
        : region_{capacity_pages(capacity)} {}
    ~VirtualArray() noexcept { destroy_elements(); }

    VirtualArray(VirtualArray const&) = delete;
    VirtualArray(VirtualArray&& other) noexcept
        : region_{std::move(other.region_)}
        , size_{std::exchange(other.size_, 0)}
        , capacity_{std::exchange(other.capacity_, 0)} {}
    auto operator=(VirtualArray const&) -> VirtualArray& = delete;
    auto operator=(VirtualArray&& other) noexcept -> VirtualArray& {
        if (this != &other) {
            destroy_elements();
            region_ = std::move(other.region_);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
        }

        return *this;
    }

    auto& operator[](this auto& self, std::size_t const index) noexcept {
        assert(index < self.size_);
        return self.data()[index];
    }

    auto size() const noexcept -> std::size_t { return size_; }
    auto empty() const noexcept -> bool { return size_ == 0; }
    auto capacity() const noexcept -> std::size_t { return capacity_; }
    auto max_size() const noexcept -> std::size_t {
        return region_.capacity_pages() * page_size() / sizeof(T);
    }

    void reserve(std::size_t const count) noexcept {
        if (count > capacity_) {
            grow(count);
        }
    }

    template <typename... Args>
    auto emplace_back(Args&&... args) -> T& {
        auto const index{size_};
        if (index == capacity_) [[unlikely]] {
            grow(index + 1);
        }

        auto* const element{std::construct_at(data() + index, std::forward<Args>(args)...)};
        size_ = index + 1;
        return *element;
    }

    void push_back(T const& value) { emplace_back(value); }
    void push_back(T&& value) { emplace_back(std::move(value)); }

    auto data() noexcept -> T* { return reinterpret_cast<T*>(region_.data()); }
    auto data() const noexcept -> T const* { return reinterpret_cast<T const*>(region_.data()); }

    auto& at(this auto& self, std::size_t const index) noexcept {
        require(index < self.size_, "VirtualArray index out of bounds");
        return self.data()[index];
    }

    auto begin(this auto& self) noexcept { return self.data(); }
    auto end(this auto& self) noexcept {
        return self.empty() ? self.data() : self.data() + self.size_;
    }

  private:
    static auto capacity_pages(Positive<std::size_t> const count) noexcept
        -> Positive<VirtualRegion::PageCount> {
        require(count <= std::numeric_limits<std::size_t>::max() / sizeof(T),
                "VirtualArray byte count overflows");
        auto const bytes{count * sizeof(T)};
        auto const pages{1 + (bytes - 1) / page_size()};
        require(std::in_range<VirtualRegion::PageCount>(pages),
                "VirtualArray page count overflows");

        return Positive<VirtualRegion::PageCount>::make(
            static_cast<VirtualRegion::PageCount>(pages));
    }

    void grow(std::size_t const count) noexcept {
        auto const page_bytes{page_size()};
        require(count <= region_.capacity_pages() * page_bytes / sizeof(T),
                "VirtualArray reservation exceeds the region");

        auto const bytes{count * sizeof(T)};
        auto const pages{1 + (bytes - 1) / page_bytes};
        require(region_.ensure_committed(pages), "Failed to commit VirtualArray pages");

        capacity_ = pages * page_bytes / sizeof(T);
    }

    void destroy_elements() noexcept {
        if (!empty()) {
            std::destroy_n(data(), size_);
        }
    }

    VirtualRegion region_;
    std::size_t size_{0};
    std::size_t capacity_{0};
};
}
