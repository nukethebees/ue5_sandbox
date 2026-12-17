#include <lispb/schema/declarations/packed_integer_value.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <string>

namespace lispb {

auto to_string(SignedMagnitude const value) -> std::string {
    return (value.negative ? "-" : "") + std::to_string(value.magnitude);
}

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
    if (!packed_integer_fits(value, 64, true)) {
        return std::nullopt;
    }

    if (!value.negative) {
        return static_cast<std::int64_t>(value.magnitude);
    }

    if (value == integer_range(64, true).min) {
        return (std::numeric_limits<std::int64_t>::min)();
    }

    return -static_cast<std::int64_t>(value.magnitude);
}

auto integer_range(std::uint32_t bits, bool signedness) -> ioj::MinMax<PackedIntegerValue> {
    auto const magnitude{bits - (signedness ? 1U : 0U)};
    return {
        PackedIntegerValue::from_parts(signedness, signedness ? std::uint64_t{1} << magnitude : 0),
        PackedIntegerValue{integer_mask(magnitude)}};
}

auto packed_integer_fits(PackedIntegerValue value, std::uint32_t bits, bool signedness) -> bool {
    if (!bits || bits > 64) {
        return false;
    }

    auto const range{integer_range(bits, signedness)};
    return value >= range.min && value <= range.max;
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
