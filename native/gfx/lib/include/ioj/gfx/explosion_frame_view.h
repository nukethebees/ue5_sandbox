#pragma once

#include <ioj/gfx/explosion_spawn.h>
#include <ioj/gfx/explosion_spawn_range.h>

#include <span>

namespace ioj {
struct ExplosionFrameView {
    float simulation_time{};
    std::span<ExplosionSpawn const> spawns{};
    std::span<ExplosionSpawnRange const> ranges{};
};
}
