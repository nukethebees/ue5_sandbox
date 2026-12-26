#pragma once

#include <lispb/cpp/integer_type.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace lispb::cpp {

[[nodiscard]] constexpr auto storage_bits(std::uint32_t bits) -> std::uint32_t {
    assert(bits > 0 && bits <= 64);
    return bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
}

[[nodiscard]] constexpr auto bit_count(IntegerWidth width) -> int {
    return 1 << std::to_underlying(width);
}

struct FixedWidthIntegerType {
    std::string_view name;
    std::string_view native_name;
    IntegerType type;
};

inline constexpr std::array fixed_width_integer_types{
    FixedWidthIntegerType{"int8", "std::int8_t", IntegerType{IntegerWidth::Bits8, true}},
    FixedWidthIntegerType{"uint8", "std::uint8_t", IntegerType{IntegerWidth::Bits8, false}},
    FixedWidthIntegerType{"int16", "std::int16_t", IntegerType{IntegerWidth::Bits16, true}},
    FixedWidthIntegerType{"uint16", "std::uint16_t", IntegerType{IntegerWidth::Bits16, false}},
    FixedWidthIntegerType{"int32", "std::int32_t", IntegerType{IntegerWidth::Bits32, true}},
    FixedWidthIntegerType{"uint32", "std::uint32_t", IntegerType{IntegerWidth::Bits32, false}},
    FixedWidthIntegerType{"int64", "std::int64_t", IntegerType{IntegerWidth::Bits64, true}},
    FixedWidthIntegerType{"uint64", "std::uint64_t", IntegerType{IntegerWidth::Bits64, false}},
};

inline auto fixed_width_integer(std::string_view spelling) -> std::optional<FixedWidthIntegerType> {
    for (auto const& entry : fixed_width_integer_types) {
        if (spelling == entry.name || spelling == entry.native_name) {
            return entry;
        }
    }

    return std::nullopt;
}
}
