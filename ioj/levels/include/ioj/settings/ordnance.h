#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <cstdint>
#include <string_view>
namespace ioj::settings {
struct Explosion {
    static constexpr std::array<std::string_view, 2> member_names{"damage", "radius"};
    bool operator==(Explosion const&) const = default;
    std::int32_t damage{250};
    ioj::PositiveFinite<float> radius{5000.0f};
};
struct Mines {
    static constexpr std::array<std::string_view, 1> member_names{"explosion"};
    bool operator==(Mines const&) const = default;
    Explosion explosion{};
};
struct Missiles {
    static constexpr std::array<std::string_view, 4> member_names{
        "explosion", "projectile_speed", "lifetime", "fire_cooldown"};
    bool operator==(Missiles const&) const = default;
    Explosion explosion{250, ioj::PositiveFinite<float>{3000.f}};
    ioj::PositiveFinite<float> projectile_speed{50000.0f};
    ioj::PositiveFinite<float> lifetime{120.0f};
    ioj::NonNegativeFinite<float> fire_cooldown{1.0f};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::Explosion> {
    static constexpr std::string_view tag{"explosion"};
    static constexpr std::array<std::string_view, 2> field_names{"damage", "radius"};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<settings::Mines> {
    static constexpr std::string_view tag{"mines"};
    static constexpr std::array<std::string_view, 1> field_names{"explosion"};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<settings::Missiles> {
    static constexpr std::string_view tag{"missiles"};
    static constexpr std::array<std::string_view, 4> field_names{
        "explosion", "projectile-speed", "lifetime", "fire-cooldown"};
};
} // namespace ioj::s7
