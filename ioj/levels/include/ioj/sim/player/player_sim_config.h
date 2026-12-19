#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/simulation_constraints.h"
#include "ioj/sim/lasers/laser_weapon_sim_config.h"
#include "ioj/sim/player/ship_laser_mode.h"
#include "ioj/sim/player/trigger_mode.h"

#include <array>
#include <string_view>
namespace ioj::sim {
struct PlayerSimConfig {
    static constexpr std::array<std::string_view, 24> member_names{"thrust_energy_max",
                                                                   "cruise_speed",
                                                                   "boost_speed",
                                                                   "brake_speed",
                                                                   "brake_deceleration",
                                                                   "emergency_brake_deceleration",
                                                                   "turn_rate",
                                                                   "roll_level_delay",
                                                                   "roll_level_rate",
                                                                   "response_settling_time",
                                                                   "response_damping_ratio",
                                                                   "boost_energy_drain",
                                                                   "brake_energy_drain",
                                                                   "energy_recharge",
                                                                   "pitch_angle_max",
                                                                   "pitch_speed",
                                                                   "yaw_angle_max",
                                                                   "yaw_speed",
                                                                   "turn_bank_angle_max",
                                                                   "turn_bank_speed",
                                                                   "laser",
                                                                   "health",
                                                                   "laser_mode",
                                                                   "laser_trigger_mode"};
    bool operator==(PlayerSimConfig const&) const = default;
    ioj::PositiveFinite<float> thrust_energy_max{1.0f};
    ioj::NonNegativeFinite<float> cruise_speed{12000.0f};
    ioj::NonNegativeFinite<float> boost_speed{30000.0f};
    ioj::NonNegativeFinite<float> brake_speed{1000.0f};
    ioj::NonNegativeFinite<float> brake_deceleration{14000.0f};
    ioj::NonNegativeFinite<float> emergency_brake_deceleration{32000.0f};
    ioj::NonNegativeFinite<float> turn_rate{60.0f};
    ioj::NonNegativeFinite<float> roll_level_delay{1.0f};
    ioj::NonNegativeFinite<float> roll_level_rate{10.0f};
    ioj::PositiveFinite<float> response_settling_time{3.0f};
    ioj::OpenInterval<float, 0, 1> response_damping_ratio{0.5f};
    ioj::NonNegativeFinite<float> boost_energy_drain{0.25f};
    ioj::NonNegativeFinite<float> brake_energy_drain{0.16666667f};
    ioj::NonNegativeFinite<float> energy_recharge{0.14285715f};
    float pitch_angle_max{30.0f};
    float pitch_speed{3.0f};
    float yaw_angle_max{30.0f};
    float yaw_speed{3.0f};
    float turn_bank_angle_max{30.0f};
    float turn_bank_speed{2.0f};
    LaserWeaponSimConfig laser{};
    settings::PositiveHealth health{Health{1000}};
    ShipLaserMode laser_mode{ShipLaserMode::Single};
    ShipTriggerMode laser_trigger_mode{ShipTriggerMode::FullAuto};
};
} // namespace ioj::sim
namespace ioj::s7 {
template <>
struct RecordSchema<sim::PlayerSimConfig> {
    static constexpr std::string_view tag{"player-ship"};
    static constexpr std::array<std::string_view, 24> field_names{"thrust-energy-max",
                                                                  "cruise-speed",
                                                                  "boost-speed",
                                                                  "brake-speed",
                                                                  "brake-deceleration",
                                                                  "emergency-brake-deceleration",
                                                                  "turn-rate",
                                                                  "roll-level-delay",
                                                                  "roll-level-rate",
                                                                  "response-settling-time",
                                                                  "response-damping-ratio",
                                                                  "boost-energy-drain",
                                                                  "brake-energy-drain",
                                                                  "energy-recharge",
                                                                  "pitch-angle-max",
                                                                  "pitch-speed",
                                                                  "yaw-angle-max",
                                                                  "yaw-speed",
                                                                  "turn-bank-angle-max",
                                                                  "turn-bank-speed",
                                                                  "laser",
                                                                  "health",
                                                                  "laser-mode",
                                                                  "laser-trigger-mode"};
};
template <>
struct TypeReader<sim::PlayerSimConfig>;
} // namespace ioj::s7
