#pragma once

#include <ioj/frame_array.h>
#include <ioj/linear_search.h>
#include <ioj/memory/memory_resource.h>

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace ioj {

template <typename T>
class LinearSet {
    static constexpr bool use_vectorisation{std::integral<T>};

  public:
    LinearSet() noexcept = default;

    // The resource must outlive the set and its storage.
    explicit LinearSet(memory::MemoryResource* const resource) noexcept
        : values_(resource) {}

    LinearSet(LinearSet const&) = delete;
    LinearSet(LinearSet&&) = delete;

    auto operator=(LinearSet const&) -> LinearSet& = delete;
    auto operator=(LinearSet&&) -> LinearSet& = delete;

    auto size() const noexcept -> std::size_t {
        if constexpr (use_vectorisation) {
            return count_;
        } else {
            return values_.size();
        }
    }

    void reserve(std::size_t const count) noexcept {
        if constexpr (use_vectorisation) {
            if (count > values_.size()) {
                values_.resize(detail::linear_capacity(count, detail::linear_block_size));
            }
        } else {
            values_.reserve(detail::linear_capacity(count));
        }
    }

    auto contains(T const& value) const -> bool {
        if constexpr (use_vectorisation) {
            return detail::linear_search_vectorised(
                       values_.data(), count_, static_cast<detail::LinearStorage<T>>(value)) <
                   count_;
        } else {
            return std::find(values_.begin(), values_.end(), value) != values_.end();
        }
    }

    template <typename Value>
        requires (std::same_as<std::remove_cvref_t<Value>, T> &&
                  std::is_nothrow_constructible_v<T, Value&&>)
    auto insert(Value&& value) noexcept -> bool {
        if (contains(value)) {
            return false;
        }

        append(std::forward<Value>(value));
        return true;
    }

    template <typename Value>
        requires (std::same_as<std::remove_cvref_t<Value>, T> &&
                  std::is_nothrow_constructible_v<T, Value&&>)
    void unchecked_insert(Value&& value) noexcept {
        assert(!contains(value));
        append(std::forward<Value>(value));
    }

    void clear() noexcept {
        if constexpr (use_vectorisation) {
            count_ = 0;
        } else {
            values_.clear();
        }
    }

  private:
    template <typename Value>
    void append(Value&& value) noexcept {
        if constexpr (use_vectorisation) {
            assert(count_ < values_.size());
            values_[count_++] = static_cast<detail::LinearStorage<T>>(value);
        } else {
            assert(values_.size() < values_.capacity());
            values_.emplace_back(std::forward<Value>(value));
        }
    }

    FrameArray<detail::LinearStorage<T>> values_;
    std::uint32_t count_{};
};
} // namespace ioj
