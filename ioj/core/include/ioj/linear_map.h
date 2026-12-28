#pragma once

#include <ioj/linear_search.h>
#include <ioj/require.h>

#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj {

template <typename K, typename V>
class LinearMap {
    static constexpr bool use_avx2{std::integral<K> && sizeof(K) == sizeof(std::uint32_t)};

  public:
    // The resource must outlive the map and its storage.
    explicit LinearMap(std::pmr::memory_resource* const resource = std::pmr::get_default_resource())
        : keys_(resource)
        , values_(resource) {}

    LinearMap(LinearMap const&) = delete;
    LinearMap(LinearMap&&) noexcept = default;
    auto operator=(LinearMap const&) -> LinearMap& = delete;
    auto operator=(LinearMap&&) -> LinearMap& = delete;

    auto size() const noexcept -> std::size_t { return values_.size(); }

    // Reallocating the values invalidates pointers and references returned by find and at.
    void reserve(std::size_t const count) noexcept {
        if constexpr (use_avx2) {
            if (count > keys_.size()) {
                constexpr auto block_size{detail::linear_block_size};
                auto const blocks{(count + block_size - 1) / block_size};
                keys_.resize(blocks * block_size);
            }
        } else {
            keys_.reserve(count);
        }

        values_.reserve(count);
    }

    template <typename Key, typename Value>
        requires (std::same_as<std::remove_cvref_t<Key>, K> &&
                  std::is_nothrow_constructible_v<K, Key&&> &&
                  std::is_nothrow_constructible_v<V, Value&&>)
    auto insert(Key&& key, Value&& value) noexcept -> bool {
        assert(has_capacity());
        if (find(key) != nullptr) {
            return false;
        }

        append(std::forward<Key>(key), std::forward<Value>(value));
        return true;
    }

    template <typename Key, typename Value>
        requires (std::same_as<std::remove_cvref_t<Key>, K> &&
                  std::is_nothrow_constructible_v<K, Key&&> &&
                  std::is_nothrow_constructible_v<V, Value&&>)
    void unchecked_insert(Key&& key, Value&& value) noexcept {
        assert(has_capacity());
        assert(find(key) == nullptr);
        append(std::forward<Key>(key), std::forward<Value>(value));
    }

    auto find(this auto& self, K const& key) -> decltype(self.values_.data()) {
        auto const count{self.values_.size()};
        if constexpr (use_avx2) {
            auto const index{detail::linear_search_avx2(
                self.keys_.data(), count, static_cast<std::uint32_t>(key))};
            return index < count ? std::addressof(self.values_[index]) : nullptr;
        } else {
            for (std::size_t index{0}; index < count; ++index) {
                if (self.keys_[index] == key) {
                    return std::addressof(self.values_[index]);
                }
            }

            return nullptr;
        }
    }

    auto& at(this auto& self, K const& key) noexcept {
        auto* const value{self.find(key)};
        ioj::require(value != nullptr, "LinearMap key not found");
        return *value;
    }

  private:
    auto has_capacity() const noexcept -> bool {
        if constexpr (use_avx2) {
            return values_.size() < values_.capacity() && values_.size() < keys_.size();
        } else {
            return keys_.size() < keys_.capacity() && values_.size() < values_.capacity();
        }
    }

    // Allocator-extended construction can still throw. Such failures are fatal.
    template <typename Key, typename Value>
    void append(Key&& key, Value&& value) noexcept {
        if constexpr (use_avx2) {
            keys_[values_.size()] = static_cast<std::uint32_t>(key);
        } else {
            keys_.emplace_back(std::forward<Key>(key));
        }

        values_.emplace_back(std::forward<Value>(value));
    }

    std::pmr::vector<std::conditional_t<use_avx2, std::uint32_t, K>> keys_;
    std::pmr::vector<V> values_;
};
} // namespace ioj
