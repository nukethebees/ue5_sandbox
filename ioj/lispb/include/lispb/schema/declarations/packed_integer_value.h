#pragma once

#include <ioj/min_max.h>

#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>

namespace lispb {
using PackedIntegerValue = SignedMagnitude;
auto integer_mask(std::uint32_t bits) -> std::uint64_t;
auto integer_range(std::uint32_t bits, bool signedness) -> ioj::MinMax<PackedIntegerValue>;
auto consecutive(PackedIntegerValue left, PackedIntegerValue right) -> bool;
auto packed_integer_fits(PackedIntegerValue value, std::uint32_t bits, bool signedness) -> bool;

[[nodiscard]] auto packed_integer_as_signed(PackedIntegerValue value)
    -> std::optional<std::int64_t>;

[[nodiscard]] auto packed_integer_fits_unsigned(PackedIntegerValue value, std::uint32_t bits)
    -> bool;

[[nodiscard]] auto packed_integer_fits_signed(PackedIntegerValue value, std::uint32_t bits) -> bool;

[[nodiscard]] auto minimum_packed_integer_bits(PackedIntegerValue minimum,
                                               PackedIntegerValue maximum,
                                               bool signed_domain) -> std::optional<std::uint8_t>;

} // namespace lispb
