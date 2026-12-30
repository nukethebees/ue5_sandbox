#pragma once

#include <ioj/virtual_array.h>

#include <lispb/indices.h>

#include <concepts>
#include <cstdint>

namespace lispb::cpp::ir {

template <typename T>
concept NumericLiteralValue = std::same_as<T, std::int8_t> || std::same_as<T, std::int16_t> ||
                              std::same_as<T, std::int32_t> || std::same_as<T, std::int64_t> ||
                              std::same_as<T, std::uint8_t> || std::same_as<T, std::uint16_t> ||
                              std::same_as<T, std::uint32_t> || std::same_as<T, std::uint64_t> ||
                              std::same_as<T, float> || std::same_as<T, double>;

struct Literals {
    ioj::VirtualArray<StringId> spelling;
};

struct NumericLiterals {
    ioj::VirtualArray<std::int8_t> i8;
    ioj::VirtualArray<std::int16_t> i16;
    ioj::VirtualArray<std::int32_t> i32;
    ioj::VirtualArray<std::int64_t> i64;
    ioj::VirtualArray<std::uint8_t> u8;
    ioj::VirtualArray<std::uint16_t> u16;
    ioj::VirtualArray<std::uint32_t> u32;
    ioj::VirtualArray<std::uint64_t> u64;
    ioj::VirtualArray<float> f32;
    ioj::VirtualArray<double> f64;
};

} // namespace lispb::cpp::ir
