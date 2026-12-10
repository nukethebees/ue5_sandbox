#pragma once

#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>

namespace lispb {
using PackedIntegerValue = SignedMagnitude;

[[nodiscard]] auto packed_integer_as_signed(PackedIntegerValue value)
    -> std::optional<std::int64_t>;

[[nodiscard]] auto packed_integer_fits_unsigned(PackedIntegerValue value, std::uint32_t bits)
    -> bool;

[[nodiscard]] auto packed_integer_fits_signed(PackedIntegerValue value, std::uint32_t bits) -> bool;

[[nodiscard]] auto minimum_packed_integer_bits(PackedIntegerValue minimum,
                                               PackedIntegerValue maximum,
                                               bool signed_domain) -> std::optional<std::uint8_t>;

} // namespace lispb
