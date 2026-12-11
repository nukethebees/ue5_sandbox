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

    auto const half_size{grid_half_size(spec)};
    if (!is_position_in_bounds(half_size, start)) {
        return false;
    }

    result.dimensions_ = spec.dimensions;
    result.current_cell_ = component_min(to_cell_coord(spec, start), spec.dimensions - 1);
    auto const delta{end - start};
    auto exit_t{1.0f};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (end[axis] > half_size[axis]) {
            exit_t = std::min(exit_t, (half_size[axis] - start[axis]) / delta[axis]);
        } else if (end[axis] < -half_size[axis]) {
            exit_t = std::min(exit_t, (-half_size[axis] - start[axis]) / delta[axis]);
        }
    }

    auto const final_position{start + delta * exit_t};
    result.end_cell_ = component_min(to_max_cell_coord(spec, final_position), spec.dimensions - 1);
    for (std::size_t axis{}; axis < 3; ++axis) {
        result.end_cell_[axis] = std::max(0, result.end_cell_[axis]);
    }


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
        result.t_deltas_[axis] =
            static_cast<double>(spec.cell_dimensions[axis]) / std::abs(delta[axis]);
    }
    return true;
}
auto GridTraversal::current_cell() const noexcept -> CellCoord {
    return current_cell_;
}
auto GridTraversal::advance() noexcept -> bool {
    if (current_cell_ == end_cell_) {
        return false;
    }
    auto next_t{no_axis_crossing_t};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (current_cell_[axis] != end_cell_[axis]) {
            next_t = std::min(next_t, next_t_[axis]);
        }
    }
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (current_cell_[axis] != end_cell_[axis] && next_t_[axis] == next_t) {
            current_cell_[axis] += steps_[axis];
            if (current_cell_[axis] < 0 || current_cell_[axis] >= dimensions_[axis]) {
                return false;
            }
            next_t_[axis] += t_deltas_[axis];
        }
    }
    return true;
}
auto GridTraversal::skip_chunk(std::uint32_t const side) noexcept -> bool {
    auto const mask{static_cast<int>(side - 1)};
    auto exit_t{no_axis_crossing_t};
    Vector3d crossings{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        crossings[axis] = no_axis_crossing_t;
        if ((current_cell_[axis] & ~mask) == (end_cell_[axis] & ~mask)) {
            continue;
        }
        auto const local{current_cell_[axis] & mask};
        auto const before_boundary{steps_[axis] > 0 ? mask - local : local};
        crossings[axis] = next_t_[axis] + before_boundary * t_deltas_[axis];
        exit_t = std::min(exit_t, crossings[axis]);
    }
    if (!std::isfinite(exit_t)) {
        return false;
    }

    for (std::size_t axis{}; axis < 3; ++axis) {
        if (next_t_[axis] > exit_t || current_cell_[axis] == end_cell_[axis]) {
            continue;
        }
        auto const local{current_cell_[axis] & mask};
        auto const to_chunk_exit{steps_[axis] > 0 ? static_cast<int>(side) - local : local + 1};
        auto const remaining{std::abs(end_cell_[axis] - current_cell_[axis])};
        auto const steps{crossings[axis] == exit_t
                             ? to_chunk_exit
                             : static_cast<int>(std::min(
                                   static_cast<double>(remaining),
                                   1. + std::floor((exit_t - next_t_[axis]) / t_deltas_[axis])))};
        current_cell_[axis] += steps * steps_[axis];
        next_t_[axis] += steps * t_deltas_[axis];
    }
    return true;
}

}
