#pragma once

#include <ioj/levels/mine_placements.h>
#include <ioj/settings/geometry_shapes.h>

#include <vector>

namespace ioj::levels {
auto minefield_positions(Minefield const& field, settings::MeshBounds const& mine)
    -> std::vector<Vector3f>;
}
