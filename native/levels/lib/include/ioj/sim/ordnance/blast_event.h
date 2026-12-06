#pragma once

#include <ioj/math_types.h>

#include <cstdint>

namespace ioj::sim::ordnance {
enum class BlastKind : std::uint8_t { Mine, PlayerMissile, Missile };

struct BlastEvent {
    Vector3f location;
    float radius;
    BlastKind kind;
};
}
