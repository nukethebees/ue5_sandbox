#pragma once

#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {
using PackedIntegerValue = SignedMagnitude;

[[nodiscard]] auto packed_integer_as_unsigned(PackedIntegerValue const value)
    -> std::optional<std::uint64_t>;

[[nodiscard]] auto packed_integer_as_signed(PackedIntegerValue const value)
    -> std::optional<std::int64_t>;

[[nodiscard]] auto packed_integer_fits_unsigned(PackedIntegerValue const value,
                                                std::uint32_t const bits) -> bool;

[[nodiscard]] auto packed_integer_fits_signed(PackedIntegerValue const value,
                                              std::uint32_t const bits) -> bool;

[[nodiscard]] auto minimum_packed_integer_bits(PackedIntegerValue const minimum,
                                               PackedIntegerValue const maximum,
                                               bool const signed_domain)
    -> std::optional<std::uint8_t>;

} // namespace lispb::codegen
