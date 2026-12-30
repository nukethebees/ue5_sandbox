#pragma once

#include <ioj/levels/mine_placements.h>
#include <ioj/settings/geometry_shapes.h>
#include <ioj/virtual_array.h>

#include <cstdint>

namespace ioj::levels {
auto append_minefield_positions(Minefield const& field,
                                settings::MeshBounds const& mine,
                                VirtualArray<Vector3f>& positions) noexcept -> std::uint32_t;
}
