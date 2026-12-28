#pragma once

#include <cstddef>
#include <cstdint>

namespace ioj::detail {
inline constexpr std::size_t linear_block_size{32};

// Keys must be initialised through the last block. A miss returns count.
auto linear_search_avx2(std::uint32_t const* keys, std::size_t count, std::uint32_t key) noexcept
    -> std::size_t;
}
