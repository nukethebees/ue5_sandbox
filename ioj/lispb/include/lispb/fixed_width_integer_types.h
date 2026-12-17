#pragma once

#include <lispb/cpp/integer_type.h>

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace lispb::cpp {

[[nodiscard]] constexpr auto bit_count(IntegerWidth width) -> int {
    return 1 << std::to_underlying(width);
}

struct FixedWidthIntegerType {
    std::string_view name;
    std::string_view native_name;
    IntegerType type;
};

inline constexpr std::array fixed_width_integer_types{
    FixedWidthIntegerType{"int8", "std::int8_t", IntegerType{IntegerWidth::bits_8, true}},
    FixedWidthIntegerType{"uint8", "std::uint8_t", IntegerType{IntegerWidth::bits_8, false}},
    FixedWidthIntegerType{"int16", "std::int16_t", IntegerType{IntegerWidth::bits_16, true}},
    FixedWidthIntegerType{"uint16", "std::uint16_t", IntegerType{IntegerWidth::bits_16, false}},
    FixedWidthIntegerType{"int32", "std::int32_t", IntegerType{IntegerWidth::bits_32, true}},
    FixedWidthIntegerType{"uint32", "std::uint32_t", IntegerType{IntegerWidth::bits_32, false}},
    FixedWidthIntegerType{"int64", "std::int64_t", IntegerType{IntegerWidth::bits_64, true}},
    FixedWidthIntegerType{"uint64", "std::uint64_t", IntegerType{IntegerWidth::bits_64, false}},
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
