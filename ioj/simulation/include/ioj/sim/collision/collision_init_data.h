#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/collision_geometry.h>
#include <ioj/sim/collision/overlap_response_config.h>
#include <ioj/sim/collision/world_aabbs.h>

namespace ioj::sim {
struct CollisionInitData {
    collision::EntityAABBs entity_bounds{};
    collision::WorldAabbs static_bounds{};
    collision::ValidCollisionGridSpec grid_spec{{{400, 400, 5}, {5000.f, 5000.f, 20000.f}}};
    OverlapResponseConfig overlap_response{};
};
} // namespace ioj::sim
