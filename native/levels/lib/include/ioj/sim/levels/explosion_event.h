#pragma once
#include <ioj/math_types.h>

#include <cstdint>

namespace ioj::sim {
using ExplosionConfigIndex = std::uint8_t;
inline constexpr ExplosionConfigIndex mine_explosion{0};
inline constexpr ExplosionConfigIndex missile_explosion{1};
inline constexpr ExplosionConfigIndex explosion_config_count{2};

// Identifies the visual configuration for a resolved blast.
struct ExplosionEvent {
    Vector3f location;
    ExplosionConfigIndex configuration;
};
}
