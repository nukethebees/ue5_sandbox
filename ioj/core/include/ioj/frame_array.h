#pragma once

#include <ioj/memory/memory_resource.h>
#include <ioj/require.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>

namespace ioj {
// Fixed-identity frame-local array. Destroy the array and finish all access before reclaiming
// storage from the borrowed resource. Reallocation invalidates views, references and iterators.
// Each operation requires nonthrowing construction for the arguments it uses. Pass resources
// for internal element allocations explicitly to element constructors.
template <typename T>
    requires (std::is_nothrow_move_constructible_v<T> && std::is_nothrow_destructible_v<T>)
class FrameArray {
  public:
    using size_type = std::uint32_t;

    FrameArray() noexcept
        : FrameArray{&memory::new_delete_resource()} {}
    explicit FrameArray(memory::MemoryResource* const resource) noexcept
        : resource_{resource} {
        assert(resource != nullptr);
    }

    FrameArray(FrameArray const&) = delete;
    FrameArray(FrameArray&&) = delete;
    auto operator=(FrameArray const&) -> FrameArray& = delete;
    auto operator=(FrameArray&&) -> FrameArray& = delete;
    ~FrameArray() noexcept {
        clear();
        deallocate(data_, capacity_);
    }

    operator std::span<T>() noexcept { return view(); }
    operator std::span<T const>() const noexcept { return view(); }

    auto size() const noexcept -> size_type { return size_; }
    auto capacity() const noexcept -> size_type { return capacity_; }
    auto empty() const noexcept -> bool { return size_ == 0; }

    void reserve(size_type const count) noexcept {
        if (count <= capacity_) {
            return;
        }

        auto* const new_data{allocate(count)};
        replace_storage(new_data, count);
    }

    void resize(size_type const count) noexcept
        requires std::is_nothrow_default_constructible_v<T>
    {
        if (count <= size_) {
            destroy_from(count);
            return;
        }

        if (count <= capacity_) {
            std::uninitialized_value_construct_n(data_ + size_, count - size_);
        } else {
            auto const new_capacity{growth_capacity(count)};
            auto* const new_data{allocate(new_capacity)};
            std::uninitialized_value_construct_n(new_data + size_, count - size_);
            replace_storage(new_data, new_capacity);
        }

        size_ = count;
    }

    // Assign newly exposed elements before reading or relocating them.
    void resize_uninitialised(size_type const count) noexcept
        requires (std::is_nothrow_default_constructible_v<T> &&
                  std::is_trivially_default_constructible_v<T> &&
                  std::is_trivially_destructible_v<T>)
    {
        if (count <= size_) {
            destroy_from(count);
            return;
        }

        reserve(count);
        std::uninitialized_default_construct_n(data_ + size_, count - size_);
        size_ = count;
    }

    void clear() noexcept { destroy_from(0); }

    void pop_back() noexcept {
        assert(!empty());
        destroy_from(size_ - 1);
    }

    void remove_at_swap(size_type const index) noexcept
        requires std::is_nothrow_move_assignable_v<T>
    {
        assert(index < size_);
        if (index + 1 != size_) {
            data_[index] = std::move(data_[size_ - 1]);
        }
        destroy_from(size_ - 1);
    }

    void push_back(T const& value) noexcept
        requires std::is_nothrow_copy_constructible_v<T>
    {
        emplace_back(value);
    }

    void push_back(T&& value) noexcept { emplace_back(std::move(value)); }

    template <typename... Args>
        requires std::is_nothrow_constructible_v<T, Args...>
    auto emplace_back(Args&&... args) noexcept -> T& {
        assert(size_ < max_supported_size);

        if (size_ < capacity_) {
            std::construct_at(data_ + size_, std::forward<Args>(args)...);
        } else {
            auto const new_capacity{growth_capacity(size_ + 1)};
            auto* const new_data{allocate(new_capacity)};

            // Consume arguments before relocation invalidates references into the array.
            std::construct_at(new_data + size_, std::forward<Args>(args)...);
            replace_storage(new_data, new_capacity);
        }

        return data_[size_++];
    }

    auto operator[](size_type const index) noexcept -> T& {
        assert(index < size_);
        return data_[index];
    }
    auto operator[](size_type const index) const noexcept -> T const& {
        assert(index < size_);
        return data_[index];
    }

    auto data() noexcept -> T* { return data_; }
    auto data() const noexcept -> T const* { return data_; }

    auto view() noexcept -> std::span<T> { return {data(), static_cast<std::size_t>(size())}; }
    auto view() const noexcept -> std::span<T const> {
        return {data(), static_cast<std::size_t>(size())};
    }

    auto begin() noexcept -> T* { return data_; }
    auto begin() const noexcept -> T const* { return data_; }
    auto end() noexcept -> T* { return size_ == 0 ? data_ : data_ + size_; }
    auto end() const noexcept -> T const* { return size_ == 0 ? data_ : data_ + size_; }
  private:
    static constexpr auto max_supported_size{static_cast<size_type>(std::min(
        {static_cast<std::size_t>(std::numeric_limits<size_type>::max()),
         std::numeric_limits<std::size_t>::max() / sizeof(T),
         static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()) / sizeof(T)}))};

    auto growth_capacity(size_type const count) const noexcept -> size_type {
        assert(count <= max_supported_size);
        auto const doubled{capacity_ > max_supported_size / 2 ? max_supported_size : capacity_ * 2};
        return std::max(count, doubled);
    }

    auto allocate(size_type const count) noexcept -> T* {
        assert(count <= max_supported_size);

        auto* const data{
            resource_->allocate(static_cast<std::size_t>(count) * sizeof(T), alignof(T))};
        require(data != nullptr, "FrameArray allocation failed");
        return static_cast<T*>(data);
    }

    void deallocate(T* const data, size_type const capacity) noexcept {
        if (data != nullptr) {
            resource_->deallocate(data, static_cast<std::size_t>(capacity) * sizeof(T), alignof(T));
        }
    }

    void destroy_from(size_type const first) noexcept {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            if (first < size_) {
                std::destroy_n(data_ + first, size_ - first);
            }
        }
        size_ = first;
    }

    void replace_storage(T* const new_data, size_type const new_capacity) noexcept {
        auto const count{size_};
        for (size_type index{}; index < count; ++index) {
            std::construct_at(new_data + index, std::move(data_[index]));
        }
        clear();
        deallocate(data_, capacity_);

        data_ = new_data;
        capacity_ = new_capacity;
        size_ = count;
    }

    memory::MemoryResource* resource_;
    T* data_{};
    size_type size_{};
    size_type capacity_{};
};
}
