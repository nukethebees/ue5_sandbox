#include <lispb/soa_mask_dimensions.h>

#include <cassert>

namespace lispb {

auto SoaMaskDimensions::append() -> SoaMaskDimensionId {
    auto const index{static_cast<std::uint32_t>(index_name.size())};
    index_name.push_back({});
    extent.push_back({});

    return SoaMaskDimensionId{index + 1};
}

}
