#pragma once

#include <ioj/constrained_value.h>
#include <ioj/settings/attack_distance_band_value.h>

namespace ioj::settings {
inline constexpr auto attack_distance_band_policy{ConstrainedValuePolicy{
    [](auto const& value) constexpr noexcept {
        return 0.f <= value.minimum_ratio && value.minimum_ratio <= value.desired_ratio &&
               value.desired_ratio <= value.maximum_ratio && value.maximum_ratio <= 1.f;
    },
    "Expected 0 <= minimum-ratio <= desired-ratio <= maximum-ratio <= 1"}};

using AttackDistanceBand = ConstrainedValue<AttackDistanceBandValue, attack_distance_band_policy>;
}
