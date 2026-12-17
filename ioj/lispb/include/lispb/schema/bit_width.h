#pragma once
#include <ioj/constrained_value.h>

#include <cstdint>

namespace lispb {
inline constexpr auto bit_width_policy{ioj::ConstrainedValuePolicy{
    [](std::uint8_t width) constexpr noexcept { return width >= 1 && width <= 64; },
    "Bit width must be between 1 and 64"}};
using BitWidth = ioj::ConstrainedValue<std::uint8_t, bit_width_policy>;
}
