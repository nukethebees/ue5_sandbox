#include "ioj/sim/collision/collision_geometry.h"

#include "ioj/vectors3f.h"
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <utility>

namespace ioj::sim::collision {
namespace {
/* **************************************** */
// Internal helpers
/* **************************************** */
constexpr std::size_t axis_count{3};

auto to_cell(float const value, float const cell_dimension, float const half_grid_extent) noexcept
    -> int {
    return static_cast<int>(std::floor((value + half_grid_extent) / cell_dimension));
}
auto to_closed_max_cell(float const value,
                        float const cell_dimension,
                        int const grid_dimension,
                        float const half_grid_extent) noexcept -> int {
    if (value == half_grid_extent) {
        return grid_dimension - 1;
    }
    return to_cell(value, cell_dimension, half_grid_extent);
}
auto to_max_cell_coord(CollisionGridSpec const spec, Vector3f const position) noexcept
    -> CellCoord {
    auto const half_size{grid_half_size(spec)};
    CellCoord result;
    for (std::size_t axis{}; axis < axis_count; ++axis) {
        result[axis] = to_closed_max_cell(
            position[axis], spec.cell_dimensions[axis], spec.dimensions[axis], half_size[axis]);
    }
    return result;
}

}

/* **************************************** */
// Grid spec
/* **************************************** */
auto num_cells(CollisionGridSpec const spec) noexcept -> GridCellCount {
    return GridCellCount{spec.dimensions.product<GridCellCount::value_type>()};
}
auto to_index(CollisionGridSpec const spec, CellCoord const coordinate) noexcept -> CellIndex {
    return CellIndex{static_cast<CellIndex::value_type>(
        coordinate.x() + coordinate.y() * spec.dimensions.x() +
        coordinate.z() * spec.dimensions.x() * spec.dimensions.y())};
}
auto to_cell_coord(float const value, float const cell_dimension, int const grid_dimension) noexcept
    -> int {
    auto const half_extent{static_cast<float>(grid_dimension) * cell_dimension * 0.5f};
    return to_cell(value, cell_dimension, half_extent);
}
auto to_cell_coord(CollisionGridSpec const spec, Vector3f const position) noexcept -> CellCoord {
    auto const half_size{grid_half_size(spec)};
    CellCoord result;
    for (std::size_t axis{}; axis < axis_count; ++axis) {
        result[axis] = to_cell(position[axis], spec.cell_dimensions[axis], half_size[axis]);
    }
    return result;
}
auto to_cell_coord_bounds(CollisionGridSpec const spec,
                          Vector3f const min_point,
                          Vector3f const max_point) noexcept -> CellCoordBounds {
    return {to_cell_coord(spec, min_point), to_max_cell_coord(spec, max_point)};
}
auto to_cell_min(int const coordinate,
                 float const cell_dimension,
                 int const grid_dimension) noexcept -> float {
    auto const half_extent{static_cast<float>(grid_dimension) * cell_dimension * 0.5f};
    return static_cast<float>(coordinate) * cell_dimension - half_extent;
}
auto to_cell_min(CollisionGridSpec const spec, CellCoord const coordinate) noexcept -> Vector3f {
    return Vector3f{coordinate} * spec.cell_dimensions - grid_half_size(spec);
}

/* **************************************** */
// Bounds queries
/* **************************************** */
auto is_cell_coord_in_bounds(CollisionGridSpec const spec, CellCoord const coordinate) noexcept
    -> bool {
    return coordinate.x() >= 0 && coordinate.x() < spec.dimensions.x() && coordinate.y() >= 0 &&
           coordinate.y() < spec.dimensions.y() && coordinate.z() >= 0 &&
           coordinate.z() < spec.dimensions.z();
}
void are_spheres_in_bounds(CollisionGridSpec const spec,
                           vectors3f::ConstView const centres,
                           float const radius,
                           std::span<SphereInBoundsResult> const results) noexcept {
    assert(static_cast<std::size_t>(centres.num()) == results.size());
    assert(std::isfinite(radius));
    assert(radius >= 0.0f);

    auto const half_size{grid_half_size(spec)};
    auto const min_x{-half_size.x() + radius};
    auto const min_y{-half_size.y() + radius};
    auto const min_z{-half_size.z() + radius};
    auto const max_x{half_size.x() - radius};
    auto const max_y{half_size.y() - radius};
    auto const max_z{half_size.z() - radius};

    auto const count{static_cast<std::size_t>(centres.num())};
    auto const xs{centres.xs()};
    auto const ys{centres.ys()};
    auto const zs{centres.zs()};
    for (std::size_t index{}; index < count; ++index) {
        auto const is_in_bounds{xs[index] >= min_x && xs[index] <= max_x && ys[index] >= min_y &&
                                ys[index] <= max_y && zs[index] >= min_z && zs[index] <= max_z};
        results[index] = static_cast<SphereInBoundsResult>(is_in_bounds);
    }
}

/* **************************************** */
// Entity geometry
/* **************************************** */
auto make_entity_world_bounds(EntityAABBs const& bounds,
                              EntityType const type,
                              Vector3f const position,
                              Quaternion4f const orientation) noexcept -> WorldAabb {
    auto const centre{position + rotate_vector(orientation, bounds.centre(type))};
    auto const local_extent{bounds.half_extents(type)};
    auto const extent{abs(rotate_vector(orientation, Vector3f{local_extent.x(), 0.0f, 0.0f})) +
                      abs(rotate_vector(orientation, Vector3f{0.0f, local_extent.y(), 0.0f})) +
                      abs(rotate_vector(orientation, Vector3f{0.0f, 0.0f, local_extent.z()}))};
    return {centre - extent, centre + extent};
}

auto get_entity_radius(EntityAABBs const& bounds, EntityType const type) noexcept -> float {
    auto const half_extents{bounds.half_extents(type)};
    return std::max({half_extents.x(), half_extents.y(), half_extents.z()});
}

/* **************************************** */
// AABB tracing
/* **************************************** */
auto trace_aabb(Vector3f const trace_start,
                Vector3f const inverse_trace_delta,
                Vector3f const trace_delta,
                Vector3f const aabb_min,
                Vector3f const aabb_max) noexcept -> float {
    float minimum_t{};
    float maximum_t{1.0f};

    for (std::size_t axis{}; axis < axis_count; ++axis) {
        auto const slab_min{aabb_min[axis]};
        auto const slab_max{aabb_max[axis]};
        auto const start{trace_start[axis]};
        auto const axis_delta{trace_delta[axis]};
        if (axis_delta == 0.0f) {
            if (start < slab_min || start > slab_max) {
                return no_trace_hit;
            }
            continue;
        }

        auto first_t{(slab_min - start) * inverse_trace_delta[axis]};
        auto second_t{(slab_max - start) * inverse_trace_delta[axis]};
        if (first_t > second_t) {
            std::swap(first_t, second_t);
        }
        minimum_t = std::max(minimum_t, first_t);
        maximum_t = std::min(maximum_t, second_t);
        if (minimum_t > maximum_t) {
            return no_trace_hit;
        }
    }
    return minimum_t;
}

auto sweep_aabb(Vector3f const trace_start,
                Vector3f const inverse_trace_delta,
                Vector3f const trace_delta,
                Vector3f const aabb_min,
                Vector3f const aabb_max,
                Vector3f const moving_half_extent) noexcept -> float {
    return trace_aabb(trace_start,
                      inverse_trace_delta,
                      trace_delta,
                      aabb_min - moving_half_extent,
                      aabb_max + moving_half_extent);
}

}
