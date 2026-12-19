#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/simulation_constraints.h"
#include "ioj/sim/lasers/laser_weapon_sim_config.h"

#include <array>
#include <string_view>
namespace ioj::sim {
struct TurretSimConfig {
    static constexpr std::array<std::string_view, 4> member_names{
        "detection_radius", "target_refresh_frequency", "laser", "max_health"};
    bool operator==(TurretSimConfig const&) const = default;
    float detection_radius{3000.0f};
    ioj::PositiveFinite<float> target_refresh_frequency{5.0f};
    LaserWeaponSimConfig laser{};
    settings::PositiveHealth max_health{Health{20}};
};
} // namespace ioj::sim
namespace ioj::s7 {
template <>
struct RecordSchema<sim::TurretSimConfig> {
    static constexpr std::string_view tag{"turrets"};
    static constexpr std::array<std::string_view, 4> field_names{
        "detection-radius", "target-refresh-frequency", "laser", "max-health"};
};
template <>
struct TypeReader<sim::TurretSimConfig>;
} // namespace ioj::s7
