#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <cstdint>
#include <string_view>
namespace ioj::sim {
struct LaserWeaponSimConfig {
    static constexpr std::array<std::string_view, 4> member_names{
        "damage", "projectile_speed", "max_distance", "fire_cooldown"};
    bool operator==(LaserWeaponSimConfig const&) const = default;
    std::int32_t damage{5};
    ioj::PositiveFinite<float> projectile_speed{10000.0f};
    ioj::PositiveFinite<float> max_distance{10000.0f};
    ioj::NonNegativeFinite<float> fire_cooldown{0.33f};
};
} // namespace ioj::sim
namespace ioj::s7 {
template <>
struct RecordSchema<sim::LaserWeaponSimConfig> {
    static constexpr std::string_view tag{"laser"};
    static constexpr std::array<std::string_view, 4> field_names{
        "damage", "projectile-speed", "max-distance", "fire-cooldown"};
};
} // namespace ioj::s7
