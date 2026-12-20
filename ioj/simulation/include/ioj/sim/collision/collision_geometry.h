#pragma once

#include "ioj/enum_array.h"
#include "ioj/math_types.h"
#include "ioj/sim/collision/collision_data.h"
#include "ioj/sim/entities/entity_type.h"
#include "ioj/vectors3f.h"
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/world_aabb.h>

#include <limits>
#include <span>

namespace ioj::sim::collision {
inline constexpr float no_trace_hit{std::numeric_limits<float>::infinity()};

struct EntityAABBs {
    constexpr void set_centre(EntityType const type, Vector3f const centre) noexcept {
        centre_xs_[type] = centre.x();
        centre_ys_[type] = centre.y();
        centre_zs_[type] = centre.z();
    }

    constexpr void set_half_extents(EntityType const type, Vector3f const half_extents) noexcept {
        half_extent_xs_[type] = half_extents.x();
        half_extent_ys_[type] = half_extents.y();
        half_extent_zs_[type] = half_extents.z();
    }

    [[nodiscard]] constexpr auto centre(EntityType const type) const noexcept -> Vector3f {
        return Vector3f{centre_xs_[type], centre_ys_[type], centre_zs_[type]};
    }
    [[nodiscard]] constexpr auto half_extents(EntityType const type) const noexcept -> Vector3f {
        return Vector3f{half_extent_xs_[type], half_extent_ys_[type], half_extent_zs_[type]};
    }
  private:
    using Values = EnumArray<float, EntityType>;

    Values centre_xs_{};
    Values centre_ys_{};
    Values centre_zs_{};
    Values half_extent_xs_{};
    Values half_extent_ys_{};
    Values half_extent_zs_{};
};

/* **************************************** */
// Grid spec
/* **************************************** */

[[nodiscard]] auto num_cells(CollisionGridSpec spec) noexcept -> GridCellCount;
[[nodiscard]] auto to_index(CollisionGridSpec spec, CellCoord coordinate) noexcept -> CellIndex;
[[nodiscard]] auto to_cell_coord(float value, float cell_dimension, int grid_dimension) noexcept
    -> int;
[[nodiscard]] auto to_cell_coord(CollisionGridSpec spec, Vector3f position) noexcept -> CellCoord;
[[nodiscard]] auto to_cell_coord_bounds(CollisionGridSpec spec,
                                        Vector3f min_point,
                                        Vector3f max_point) noexcept -> CellCoordBounds;
[[nodiscard]] auto to_cell_min(int coordinate, float cell_dimension, int grid_dimension) noexcept
    -> float;
[[nodiscard]] auto to_cell_min(CollisionGridSpec spec, CellCoord coordinate) noexcept -> Vector3f;

/* **************************************** */
// Bounds queries
/* **************************************** */
[[nodiscard]] auto is_cell_coord_in_bounds(CollisionGridSpec spec, CellCoord coordinate) noexcept
    -> bool;
void are_spheres_in_bounds(CollisionGridSpec spec,
                           vectors3f::ConstView centres,
                           float radius,
                           std::span<SphereInBoundsResult> results) noexcept;

/* **************************************** */
// Entity geometry
/* **************************************** */
[[nodiscard]] auto make_entity_world_bounds(EntityAABBs const& bounds,
                                            EntityType type,
                                            Vector3f position,
                                            Quaternion4f orientation) noexcept -> WorldAabb;
[[nodiscard]] auto get_entity_radius(EntityAABBs const& bounds, EntityType type) noexcept -> float;

/* **************************************** */
// AABB tracing
/* **************************************** */
[[nodiscard]] auto trace_aabb(Vector3f trace_start,
                              Vector3f inverse_trace_delta,
                              Vector3f trace_delta,
                              Vector3f aabb_min,
                              Vector3f aabb_max) noexcept -> float;

// Sweep the moving half extent along the trace against the target bounds.
[[nodiscard]] auto sweep_aabb(Vector3f trace_start,
                              Vector3f inverse_trace_delta,
                              Vector3f trace_delta,
                              Vector3f aabb_min,
                              Vector3f aabb_max,
                              Vector3f moving_half_extent) noexcept -> float;

}
