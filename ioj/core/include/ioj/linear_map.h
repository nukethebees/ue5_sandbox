#pragma once

#include <ioj/frame_array.h>
#include <ioj/linear_search.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/require.h>

#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

namespace ioj {

template <typename K, typename V>
class LinearMap {
    static constexpr bool use_vectorisation{std::integral<K>};

  public:
    LinearMap() noexcept = default;

    // The resource must outlive the map and its storage.
    explicit LinearMap(memory::MemoryResource* const resource) noexcept
        : keys_(resource)
        , values_(resource) {}

    LinearMap(LinearMap const&) = delete;
    LinearMap(LinearMap&&) = delete;
    auto operator=(LinearMap const&) -> LinearMap& = delete;
    auto operator=(LinearMap&&) -> LinearMap& = delete;

    auto size() const noexcept -> std::size_t { return values_.size(); }

    // Reallocating the values invalidates pointers and references returned by find and at.
    void reserve(std::size_t const count) noexcept {
        if constexpr (use_vectorisation) {
            if (count > keys_.size()) {
                keys_.resize(detail::linear_capacity(count, detail::linear_block_size));
            }
        } else {
            keys_.reserve(detail::linear_capacity(count));
        }

        values_.reserve(detail::linear_capacity(count));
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
        if constexpr (use_vectorisation) {
            auto const index{detail::linear_search_vectorised(
                self.keys_.data(), count, static_cast<detail::LinearStorage<K>>(key))};
            return index < count ? self.values_.data() + index : nullptr;
        } else {
            for (std::uint32_t index{0}; index < count; ++index) {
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
        if constexpr (use_vectorisation) {
            return values_.size() < values_.capacity() && values_.size() < keys_.size();
        } else {
            return keys_.size() < keys_.capacity() && values_.size() < values_.capacity();
        }
    }

    template <typename Key, typename Value>
    void append(Key&& key, Value&& value) noexcept {
        if constexpr (use_vectorisation) {
            keys_[values_.size()] = static_cast<detail::LinearStorage<K>>(key);
        } else {
            keys_.emplace_back(std::forward<Key>(key));
        }

        values_.emplace_back(std::forward<Value>(value));
    }

    FrameArray<detail::LinearStorage<K>> keys_;
    FrameArray<V> values_;
};
} // namespace ioj
