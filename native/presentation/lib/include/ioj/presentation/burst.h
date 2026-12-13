#pragma once

#include <ioj/gfx/explosion_style_index.h>
#include <ioj/math_types.h>
#include <ioj/sim/tick_count.h>

namespace ioj::presentation {
struct Burst {
    sim::TickCount delay;
    Vector3f offset;
    ExplosionStyleIndex style;
};
}
