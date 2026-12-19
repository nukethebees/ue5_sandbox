#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/attack_distance_band.h"
#include "ioj/settings/simulation_constraints.h"
#include "ioj/sim/lasers/laser_weapon_sim_config.h"

#include <array>
#include <string_view>
namespace ioj::sim {
struct FighterSimConfig {
    static constexpr std::array<std::string_view, 19> member_names{
        "max_live_auto_spawned_fighters",
        "fire_dot_product_threshold",
        "attack_distance_band",
        "speed",
        "turn_speed_unitless",
        "avoidance_clear_update_frequency",
        "avoidance_update_frequency",
        "avoidance_active_update_frequency",
        "avoidance_immediate_update_frequency",
        "avoidance_lookahead_time",
        "avoidance_clearance_buffer",
        "separation_radius",
        "separation_strength",
        "steering_memory_duration",
        "dense_traffic_neighbour_threshold",
        "laser",
        "health",
        "attack_retry_cooldown",
        "los_check_buffer"};
    bool operator==(FighterSimConfig const&) const = default;
    ioj::NonNegative<std::int32_t> max_live_auto_spawned_fighters{2000};
    settings::DotProduct fire_dot_product_threshold{0.95f};
    settings::AttackDistanceBand attack_distance_band{};
    float speed{2000.0f};
    float turn_speed_unitless{1.0f};
    ioj::PositiveFinite<float> avoidance_clear_update_frequency{2.0f};
    ioj::PositiveFinite<float> avoidance_update_frequency{5.0f};
    ioj::PositiveFinite<float> avoidance_active_update_frequency{12.0f};
    ioj::PositiveFinite<float> avoidance_immediate_update_frequency{30.0f};
    ioj::NonNegativeFinite<float> avoidance_lookahead_time{1.0f};
    ioj::NonNegativeFinite<float> avoidance_clearance_buffer{100.0f};
    ioj::PositiveFinite<float> separation_radius{2000.0f};
    ioj::NonNegativeFinite<float> separation_strength{1.0f};
    ioj::NonNegativeFinite<float> steering_memory_duration{0.75f};
    settings::NeighbourThreshold dense_traffic_neighbour_threshold{4};
    LaserWeaponSimConfig laser{};
    settings::PositiveHealth health{Health{50}};
    ioj::NonNegativeFinite<float> attack_retry_cooldown{0.15f};
    float los_check_buffer{100.0f};
};
} // namespace ioj::sim
namespace ioj::s7 {
template <>
struct RecordSchema<sim::FighterSimConfig> {
    static constexpr std::string_view tag{"fighters"};
    static constexpr std::array<std::string_view, 19> field_names{
        "max-live-auto-spawned-fighters",
        "fire-dot-product-threshold",
        "attack-distance-band",
        "speed",
        "turn-speed-unitless",
        "avoidance-clear-update-frequency",
        "avoidance-update-frequency",
        "avoidance-active-update-frequency",
        "avoidance-immediate-update-frequency",
        "avoidance-lookahead-time",
        "avoidance-clearance-buffer",
        "separation-radius",
        "separation-strength",
        "steering-memory-duration",
        "dense-traffic-neighbour-threshold",
        "laser",
        "health",
        "attack-retry-cooldown",
        "los-check-buffer"};
};
template <>
struct TypeReader<sim::FighterSimConfig>;
} // namespace ioj::s7
