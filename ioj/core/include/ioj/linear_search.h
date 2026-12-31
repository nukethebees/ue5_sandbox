#pragma once

#include <ioj/require.h>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace ioj::detail {
inline constexpr std::size_t linear_block_size{32};

inline auto linear_capacity(std::size_t const count, std::size_t const block_size = 1) noexcept
    -> std::uint32_t {
    require(count <= std::numeric_limits<std::uint32_t>::max() - (block_size - 1),
            "Linear container capacity exceeded");
    return static_cast<std::uint32_t>((count + block_size - 1) / block_size * block_size);
}

template <typename T>
using LinearStorage = std::conditional_t<
    !std::integral<T>,
    T,
    std::conditional_t<
        sizeof(T) == 1,
        std::uint8_t,
        std::conditional_t<sizeof(T) == 2,
                           std::uint16_t,
                           std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>>>>;

// Keys must be initialised through the last block. A miss returns count.
template <typename T>
auto linear_search_vectorised(T const* keys, std::size_t count, T key) noexcept -> std::size_t;

extern template auto linear_search_vectorised(std::uint8_t const*,
                                              std::size_t,
                                              std::uint8_t) noexcept -> std::size_t;
extern template auto linear_search_vectorised(std::uint16_t const*,
                                              std::size_t,
                                              std::uint16_t) noexcept -> std::size_t;
extern template auto linear_search_vectorised(std::uint32_t const*,
                                              std::size_t,
                                              std::uint32_t) noexcept -> std::size_t;
extern template auto linear_search_vectorised(std::uint64_t const*,
                                              std::size_t,
                                              std::uint64_t) noexcept -> std::size_t;
}
