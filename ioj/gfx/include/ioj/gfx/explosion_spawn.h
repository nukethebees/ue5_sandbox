#pragma once

#include <ioj/gfx/explosion_style_index.h>
#include <ioj/math_types.h>

namespace ioj {
struct ExplosionSpawn {
    Vector3f centre;
    ExplosionStyleIndex configuration;
};
}
