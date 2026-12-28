#pragma once

#include <ioj/linear_search.h>

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <memory_resource>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj {

template <typename T>
class LinearSet {
    static constexpr bool use_vectorisation{std::integral<T>};

  public:
    // The resource must outlive the set and its storage.
    explicit LinearSet(std::pmr::memory_resource* const resource = std::pmr::get_default_resource())
        : values_(resource) {}

    LinearSet(LinearSet const&) = delete;
    LinearSet(LinearSet&& other) noexcept
        : values_(std::move(other.values_))
        , count_(std::exchange(other.count_, 0)) {}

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
                constexpr auto block_size{detail::linear_block_size};
                auto const blocks{(count + block_size - 1) / block_size};
                values_.resize(blocks * block_size);
            }
        } else {
            values_.reserve(count);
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

    std::pmr::vector<detail::LinearStorage<T>> values_;
    std::size_t count_{};
};
} // namespace ioj
