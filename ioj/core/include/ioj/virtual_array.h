#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/require.h>

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>

namespace ioj {

// Grow without relocating existing elements.
template <typename T>
class VirtualArray {
    static constexpr auto max_page_count{
        std::numeric_limits<memory::VirtualRegion::PageCount>::max()};
    static constexpr auto max_pages_in_size_t{std::numeric_limits<std::size_t>::max() /
                                              memory::os_page_size};

    static_assert(alignof(T) <= memory::os_page_size);
    static_assert(max_page_count <= max_pages_in_size_t);

  public:
    using size_type = std::uint32_t;

    constexpr VirtualArray() noexcept = default;
    explicit constexpr VirtualArray(Positive<size_type> const capacity) noexcept
        : region_{capacity_pages(capacity)} {}
    ~VirtualArray() noexcept { clear(); }

    VirtualArray(VirtualArray const&) = delete;
    constexpr VirtualArray(VirtualArray&& other) noexcept
        : region_{std::move(other.region_)}
        , size_{std::exchange(other.size_, 0)}
        , capacity_{std::exchange(other.capacity_, 0)} {}
    auto operator=(VirtualArray const&) -> VirtualArray& = delete;
    auto operator=(VirtualArray&& other) noexcept -> VirtualArray& {
        if (this != &other) {
            clear();
            region_ = std::move(other.region_);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
        }

        return *this;
    }

    auto& operator[](this auto& self, size_type const index) noexcept {
        assert(index < self.size_);
        return self.data()[index];
    }

    auto operator==(VirtualArray const& other) const -> bool
        requires std::equality_comparable<T>
    {
        return std::ranges::equal(*this, other);
    }

    auto size() const noexcept -> size_type { return size_; }
    auto empty() const noexcept -> bool { return size_ == 0; }
    auto capacity() const noexcept -> size_type { return capacity_; }
    auto max_size() const noexcept -> size_type {
        return element_capacity(region_.capacity_pages() * memory::os_page_size);
    }

    void clear() noexcept {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            std::destroy_n(data(), size_);
        }

        size_ = 0;
    }

    void remove_prefix(size_type const count) noexcept(std::is_nothrow_move_assignable_v<T>) {
        assert(count <= size_);
        if (count == 0) {
            return;
        }

        std::move(begin() + count, end(), begin());
        remove_suffix(count);
    }

    void remove_suffix(size_type const count) noexcept {
        assert(count <= size_);

        if constexpr (!std::is_trivially_destructible_v<T>) {
            std::destroy_n(end() - count, count);
        }

        size_ -= count;
    }

    void reserve(size_type const element_count) noexcept {
        if (element_count > capacity_) {
            require(element_count <= max_size(), "VirtualArray reservation exceeded");
            unchecked_grow(element_count);
        }
    }

    template <typename... Args>
    auto emplace_back(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>) -> T& {
        auto const index{size_};
        if (index == capacity_) [[unlikely]] {
            require(index < max_size(), "VirtualArray capacity exhausted");
            unchecked_grow(index + 1);
        }

        auto* const element{std::construct_at(data() + index, std::forward<Args>(args)...)};
        size_ = index + 1;
        return *element;
    }

    void push_back(T const& value) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        emplace_back(value);
    }
    void push_back(T&& value) noexcept(std::is_nothrow_move_constructible_v<T>) {
        emplace_back(std::move(value));
    }

    // Unchecked insertion requires size() < capacity().
    template <typename... Args>
    auto
        unchecked_emplace_back(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>)
            -> T& {
        assert(size_ < capacity_);

        auto const index{size_};
        auto* const element{std::construct_at(data() + index, std::forward<Args>(args)...)};
        size_ = index + 1;
        return *element;
    }

    void unchecked_push_back(T const& value) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        unchecked_emplace_back(value);
    }
    void unchecked_push_back(T&& value) noexcept(std::is_nothrow_move_constructible_v<T>) {
        unchecked_emplace_back(std::move(value));
    }

    auto add_defaulted(size_type const count) noexcept(std::is_nothrow_default_constructible_v<T>)
        -> std::span<T> {
        if (count == 0) {
            return {end(), 0};
        }

        auto const final_size{reserve_append(count)};
        auto* const first{end()};
        std::uninitialized_value_construct_n(first, count);
        size_ = final_size;
        return {first, count};
    }

    // Assign every appended element before reading it.
    auto add_uninitialised(size_type const count) noexcept(
        std::is_nothrow_default_constructible_v<T>) -> std::span<T>
        requires std::is_trivially_default_constructible_v<T>
    {
        if (count == 0) {
            return {end(), 0};
        }

        auto const final_size{reserve_append(count)};
        auto* const first{end()};
        std::uninitialized_default_construct_n(first, count);
        size_ = final_size;
        return {first, count};
    }

    void push_back(std::span<T const> const values) noexcept(
        std::is_nothrow_copy_constructible_v<T>) {
        if (values.empty()) {
            return;
        }

        auto const final_size{reserve_append(values.size())};
        std::uninitialized_copy_n(values.data(), values.size(), end());
        size_ = final_size;
    }

    // The entire span must fit in the remaining committed capacity.
    void unchecked_push_back(std::span<T const> const values) noexcept(
        std::is_nothrow_copy_constructible_v<T>) {
        assert(values.size() <= capacity_ - size_);

        if (values.empty()) {
            return;
        }

        auto const final_size{size_ + static_cast<size_type>(values.size())};
        std::uninitialized_copy_n(values.data(), values.size(), end());
        size_ = final_size;
    }

    auto data() noexcept -> T* { return reinterpret_cast<T*>(region_.data()); }
    auto data() const noexcept -> T const* { return reinterpret_cast<T const*>(region_.data()); }

    auto& at(this auto& self, size_type const index) noexcept {
        require(index < self.size_, "VirtualArray index out of bounds");
        return self.data()[index];
    }

    auto begin(this auto& self) noexcept { return self.data(); }
    auto end(this auto& self) noexcept { return self.data() + self.size_; }

  private:
    static auto element_capacity(std::size_t const bytes) noexcept -> size_type {
        return static_cast<size_type>(
            std::min<std::size_t>(bytes / sizeof(T), std::numeric_limits<size_type>::max()));
    }

    static constexpr auto required_pages(size_type const element_count) noexcept
        -> memory::VirtualRegion::PageCount {
        auto const bytes{element_count * sizeof(T)};
        return static_cast<memory::VirtualRegion::PageCount>(1 +
                                                             (bytes - 1) / memory::os_page_size);
    }

    static constexpr auto capacity_pages(Positive<size_type> const element_count) noexcept
        -> Positive<memory::VirtualRegion::PageCount> {
        constexpr auto maximum{memory::VirtualRegion::max_capacity_pages * memory::os_page_size /
                               sizeof(T)};
        if constexpr (maximum < std::numeric_limits<size_type>::max()) {
            require(element_count <= maximum, "VirtualArray page count overflows");
        }

        return Positive<memory::VirtualRegion::PageCount>::make(required_pages(element_count));
    }

    auto reserve_append(std::size_t const additional_count) noexcept -> size_type {
        if (additional_count > capacity_ - size_) [[unlikely]] {
            require(additional_count <= max_size() - size_, "VirtualArray reservation exceeded");
            unchecked_grow(size_ + static_cast<size_type>(additional_count));
        }

        return size_ + static_cast<size_type>(additional_count);
    }

    void unchecked_grow(size_type const element_count) noexcept {
        assert(element_count > capacity_);
        assert(element_count <= max_size());

        auto const pages{required_pages(element_count)};
        region_.unchecked_ensure_committed(pages);

        capacity_ = element_capacity(region_.committed_pages() * memory::os_page_size);
    }

    memory::VirtualRegion region_;
    size_type size_{0};
    size_type capacity_{0};
};
}
