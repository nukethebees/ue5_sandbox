#pragma once

#include <ioj/constrained_value.h>
#include <ioj/levels/grid_dimensions.h>
#include <ioj/sim/collision/collision_grid_spec.h>
#include <ioj/vector_value_math.h>

namespace ioj::sim::collision {
[[nodiscard]] constexpr auto grid_half_size(CollisionGridSpec const spec) noexcept -> Vector3f {
    return Vector3f{spec.dimensions} * spec.cell_dimensions * 0.5f;
}

inline constexpr auto collision_grid_spec_policy{ConstrainedValuePolicy{
    [](CollisionGridSpec const spec) constexpr noexcept {
        auto const dims{spec.dimensions};
        auto const cell{spec.cell_dimensions};
        return levels::grid_cell_count_fits(dims.x(), dims.y(), dims.z()) && cell.x() > 0.f &&
               cell.y() > 0.f && cell.z() > 0.f && is_finite(grid_half_size(spec));
    },
    "Collision grid requires positive dimensions and cell sizes, a 32-bit cell count and finite "
    "extents"}};
using ValidCollisionGridSpec = ConstrainedValue<CollisionGridSpec, collision_grid_spec_policy>;

[[nodiscard]] inline auto is_position_in_bounds(Vector3f const half_size,
                                                Vector3f const position) noexcept -> bool {
    return position.x() >= -half_size.x() && position.x() < half_size.x() &&
           position.y() >= -half_size.y() && position.y() < half_size.y() &&
           position.z() >= -half_size.z() && position.z() < half_size.z();
}
}
