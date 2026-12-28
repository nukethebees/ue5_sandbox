#include <ioj/linear_search.h>

#include <hwy/highway.h>

#include <cstddef>
#include <cstdint>

HWY_BEFORE_NAMESPACE();
namespace ioj::detail {
namespace hn = hwy::HWY_NAMESPACE;

template <typename T>
auto linear_search_vectorised(T const* const keys, std::size_t const count, T const key) noexcept
    -> std::size_t {
    constexpr hn::CappedTag<T, linear_block_size> d{};
    auto const lanes{hn::Lanes(d)};
    auto const needle{hn::Set(d, key)};

    for (std::size_t block{}; block < count; block += linear_block_size) {
        for (std::size_t offset{}; offset < linear_block_size; offset += lanes) {
            auto const base{block + offset};
            auto const matches{hn::Eq(hn::LoadU(d, keys + base), needle)};
            auto const lane{hn::FindFirstTrue(d, matches)};
            if (lane >= 0) {
                auto const index{base + static_cast<std::size_t>(lane)};
                return index < count ? index : count;
            }
        }
    }

    return count;
}

template auto linear_search_vectorised(std::uint8_t const*, std::size_t, std::uint8_t) noexcept
    -> std::size_t;
template auto linear_search_vectorised(std::uint16_t const*, std::size_t, std::uint16_t) noexcept
    -> std::size_t;
template auto linear_search_vectorised(std::uint32_t const*, std::size_t, std::uint32_t) noexcept
    -> std::size_t;
template auto linear_search_vectorised(std::uint64_t const*, std::size_t, std::uint64_t) noexcept
    -> std::size_t;
}
HWY_AFTER_NAMESPACE();
