#pragma once
#include <ioj/math_types.h>

#include <cstdint>

namespace ioj::sim {
enum class ExplosionStyle : std::uint8_t { Mine, Missile };

struct ExplosionEvent {
    Vector3f location;
    ExplosionStyle style;
};
}
