#pragma once

#include "ioj/ismc/quat32_packing.h"
#include "ioj/ismc/render.h"
#include "ioj/math_types.h"

#include <cstdint>

namespace ioj::ismc {

// Radius is measured about the mesh origin, including an off-centre mesh AABB.
[[nodiscard]] constexpr auto geometry_error(float mesh_radius) noexcept -> float {
    return mesh_radius * rotation_error_chord;
}

}
