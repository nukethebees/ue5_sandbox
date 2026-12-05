#include "power_kernels.h"

#include <hwy/highway.h>

HWY_BEFORE_NAMESPACE();
namespace ioj::sim::economy_detail {
void include_neighbours_avx2(std::uint64_t* visited,
                             std::uint64_t* pending,
                             std::uint64_t const* adjacent,
                             std::size_t words) {
    namespace hn = hwy::HWY_NAMESPACE;
    constexpr hn::FixedTag<std::uint64_t, 4> lanes{};
    for (std::size_t i{}; i < words; i += 4) {
        auto const links{hn::LoadU(lanes, adjacent + i)};
        auto const seen{hn::LoadU(lanes, visited + i)};
        auto const discovered{hn::AndNot(seen, links)};
        hn::StoreU(hn::Or(hn::LoadU(lanes, pending + i), discovered), lanes, pending + i);
        hn::StoreU(hn::Or(seen, links), lanes, visited + i);
    }
}
void changed_turrets_avx2(std::uint64_t* changed,
                          std::uint64_t const* previous,
                          std::uint64_t const* current,
                          std::size_t words) {
    namespace hn = hwy::HWY_NAMESPACE;
    constexpr hn::FixedTag<std::uint64_t, 4> lanes{};
    for (std::size_t i{}; i < words; i += 4) {
        hn::StoreU(hn::Xor(hn::LoadU(lanes, previous + i), hn::LoadU(lanes, current + i)),
                   lanes,
                   changed + i);
    }
}
}
HWY_AFTER_NAMESPACE();
