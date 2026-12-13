#pragma once

#include <ioj/gfx/explosion_style_index.h>
#include <ioj/math_types.h>

#include <type_traits>

namespace ioj {
struct ExplosionSpawn {
    Vector3f centre;
    ExplosionStyleIndex configuration;
};

static_assert(sizeof(ExplosionSpawn) == 16 && std::is_trivially_copyable_v<ExplosionSpawn>);
}
