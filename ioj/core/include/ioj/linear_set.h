#pragma once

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
  public:
    // The resource must outlive the set and its storage.
    explicit LinearSet(std::pmr::memory_resource* const resource = std::pmr::get_default_resource())
        : values_(resource) {}

    LinearSet(LinearSet const&) = delete;
    LinearSet(LinearSet&&) noexcept = default;
    auto operator=(LinearSet const&) -> LinearSet& = delete;
    auto operator=(LinearSet&&) -> LinearSet& = delete;

    auto size() const noexcept -> std::size_t { return values_.size(); }

    void reserve(std::size_t const count) noexcept { values_.reserve(count); }

    auto contains(T const& value) const -> bool {
        return std::find(values_.begin(), values_.end(), value) != values_.end();
    }

    template <typename Value>
        requires (std::same_as<std::remove_cvref_t<Value>, T> &&
                  std::is_nothrow_constructible_v<T, Value&&>)
    auto insert(Value&& value) noexcept -> bool {
        assert(values_.size() < values_.capacity());
        if (contains(value)) {
            return false;
        }

        values_.emplace_back(std::forward<Value>(value));
        return true;
    }

    template <typename Value>
        requires (std::same_as<std::remove_cvref_t<Value>, T> &&
                  std::is_nothrow_constructible_v<T, Value&&>)
    void unchecked_insert(Value&& value) noexcept {
        assert(values_.size() < values_.capacity());
        assert(!contains(value));
        values_.emplace_back(std::forward<Value>(value));
    }

    void clear() noexcept { values_.clear(); }

  private:
    std::pmr::vector<T> values_;
};
} // namespace ioj
