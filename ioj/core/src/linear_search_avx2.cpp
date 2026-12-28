#include <ioj/linear_search.h>

#include <hwy/highway.h>

#include <cstddef>
#include <cstdint>

static_assert(HWY_TARGET == HWY_AVX2);

HWY_BEFORE_NAMESPACE();
namespace ioj::detail {
namespace hn = hwy::HWY_NAMESPACE;

auto linear_search_avx2(std::uint32_t const* const keys,
                        std::size_t const count,
                        std::uint32_t const key) noexcept -> std::size_t {
    constexpr hn::ScalableTag<std::uint32_t> d{};
    constexpr auto lanes{HWY_LANES(std::uint32_t)};
    static_assert(lanes == 8);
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
}
HWY_AFTER_NAMESPACE();
