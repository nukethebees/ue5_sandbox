#include <ioj/sim/collision/grid_traversal.h>

#include <ioj/sim/collision/collision_grid.h>

#include <algorithm>
#include <cmath>

namespace ioj::sim::collision {
/* **************************************** */
// Grid traversal
/* **************************************** */
auto GridTraversal::create(CollisionGridSpec const spec,
                           Vector3f const start,
                           Vector3f const end,
                           GridTraversal& result) noexcept -> bool {
    if (!is_configured(spec)) {
        return false;
    }

    if (!is_position_in_bounds(grid_half_size(spec), start)) {
        return false;
    }

    result.dimensions_ = spec.dimensions;
    result.current_cell_ = component_min(to_cell_coord(spec, start), spec.dimensions - 1);
    auto const delta{end - start};
    auto const cell_min{to_cell_min(spec, result.current_cell_)};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (delta[axis] == 0.0f) {
            result.steps_[axis] = 0;
            result.next_t_[axis] = no_axis_crossing_t;
            result.t_deltas_[axis] = no_axis_crossing_t;
            continue;
        }

        result.steps_[axis] = delta[axis] > 0.0f ? 1 : -1;
        auto const next_boundary{cell_min[axis] +
                                 (result.steps_[axis] > 0 ? spec.cell_dimensions[axis] : 0.0f)};
        result.next_t_[axis] = (next_boundary - start[axis]) / delta[axis];
        result.t_deltas_[axis] = spec.cell_dimensions[axis] / std::abs(delta[axis]);
    }
    return true;
}
auto GridTraversal::current_cell() const noexcept -> CellCoord {
    return current_cell_;
}
auto GridTraversal::advance() noexcept -> bool {
    auto const next_t{std::min({next_t_.x(), next_t_.y(), next_t_.z()})};
    if (next_t > 1.0f) {
        return false;
    }
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (next_t_[axis] == next_t) {
            current_cell_[axis] += steps_[axis];
            if (current_cell_[axis] < 0 || current_cell_[axis] >= dimensions_[axis]) {
                return false;
            }
            next_t_[axis] += t_deltas_[axis];
        }
    }
    return true;
}
}
