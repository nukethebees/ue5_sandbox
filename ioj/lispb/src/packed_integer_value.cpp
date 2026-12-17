#include <lispb/schema/declarations/packed_integer_value.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <string>

namespace lispb {
auto to_string(SignedMagnitude const value) -> std::string {
    return (value.negative ? "-" : "") + std::to_string(value.magnitude);
}
}

namespace lispb {
auto integer_mask(std::uint32_t bits) -> std::uint64_t {
    return bits == 64 ? (std::numeric_limits<std::uint64_t>::max)()
                      : (std::uint64_t{1} << bits) - 1;
}

auto consecutive(PackedIntegerValue left, PackedIntegerValue right) -> bool {
    if (left.negative) {
        return left.magnitude == 1 ? right.magnitude == 0
                                   : right.negative && right.magnitude == left.magnitude - 1;
    }
    return !right.negative && left.magnitude != (std::numeric_limits<std::uint64_t>::max)() &&
           right.magnitude == left.magnitude + 1;
}

auto packed_integer_as_signed(PackedIntegerValue const value) -> std::optional<std::int64_t> {
    constexpr auto minimum_magnitude{std::uint64_t{1} << 63};
    if (!value.negative) {
        if (value.magnitude >
            static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) {
            return std::nullopt;
        }
        return static_cast<std::int64_t>(value.magnitude);
    }
    if (value.magnitude > minimum_magnitude) {
        return std::nullopt;
    }
    if (value.magnitude == minimum_magnitude) {
        return (std::numeric_limits<std::int64_t>::min)();
    }
    return -static_cast<std::int64_t>(value.magnitude);
}
auto packed_integer_fits_unsigned(PackedIntegerValue const value, std::uint32_t const bits)
    -> bool {
    if (value.negative || bits == 0 || bits > 64) {
        return false;
    }
    return bits == 64 || value.magnitude < (std::uint64_t{1} << bits);
}
auto packed_integer_fits_signed(PackedIntegerValue const value, std::uint32_t const bits) -> bool {
    if (bits == 0 || bits > 64) {
        return false;
    }
    auto const negative_limit{bits == 64 ? (std::uint64_t{1} << 63)
                                         : (std::uint64_t{1} << (bits - 1))};
    return value.negative ? value.magnitude <= negative_limit : value.magnitude < negative_limit;
}
auto integer_range(std::uint32_t bits, bool signedness) -> ioj::MinMax<PackedIntegerValue> {
    auto const magnitude{bits - (signedness ? 1U : 0U)};
    return {
        PackedIntegerValue::from_parts(signedness, signedness ? std::uint64_t{1} << magnitude : 0),
        PackedIntegerValue{integer_mask(magnitude)}};
}
auto packed_integer_fits(PackedIntegerValue value, std::uint32_t bits, bool signedness) -> bool {
    return signedness ? packed_integer_fits_signed(value, bits)
                      : packed_integer_fits_unsigned(value, bits);
}
auto minimum_packed_integer_bits(PackedIntegerValue const minimum,
                                 PackedIntegerValue const maximum,
                                 bool const signed_domain) -> std::optional<std::uint8_t> {
    if (maximum < minimum) {
        return std::nullopt;
    }
    for (auto bits{std::uint8_t{1}}; bits <= 64; ++bits) {
        if (packed_integer_fits(minimum, bits, signed_domain) &&
            packed_integer_fits(maximum, bits, signed_domain)) {
            return bits;
        }
    }
    return std::nullopt;
}

} // namespace lispb
