#pragma once

#include <ioj/levels/grid_dimensions.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/sim/collision/collision_grid_spec.h>
#include <ioj/vector_value_math.h>
#include <ioj/world_aabb.h>

#include <cassert>
#include <cstdint>
#include <span>

namespace ioj::sim::collision {
[[nodiscard]] inline auto is_configured(CollisionGridSpec const spec) noexcept -> bool {
    if (spec.dimensions.x() <= 0 || spec.dimensions.y() <= 0 || spec.dimensions.z() <= 0 ||
        !is_positive_finite(spec.cell_dimensions)) {
        return false;
    }

    return levels::chunk_directory_fits(
        spec.dimensions.x(), spec.dimensions.y(), spec.dimensions.z(), spec.chunk_side);
}

[[nodiscard]] inline auto grid_half_size(CollisionGridSpec const spec) noexcept -> Vector3f {
    return Vector3f{spec.dimensions} * spec.cell_dimensions * 0.5f;
}

[[nodiscard]] inline auto is_position_in_bounds(Vector3f const half_size,
                                                Vector3f const position) noexcept -> bool {
    return position.x() >= -half_size.x() && position.x() < half_size.x() &&
           position.y() >= -half_size.y() && position.y() < half_size.y() &&
           position.z() >= -half_size.z() && position.z() < half_size.z();
}

[[nodiscard]] inline auto to_cell_min(CollisionGridSpec const spec,
                                      CellCoord const coordinate) noexcept -> Vector3f {
    return Vector3f{coordinate} * spec.cell_dimensions - grid_half_size(spec);
}

struct CollisionChunkView {
    [[nodiscard]] auto world_bounds(std::uint32_t const index) const noexcept -> WorldAABB {
        assert(is_configured(spec));
        auto const side{spec.chunk_side};
        auto const chunks_x{levels::chunk_axis_count(spec.dimensions.x(), side)};
        auto const chunks_y{levels::chunk_axis_count(spec.dimensions.y(), side)};
        auto const yz{index / chunks_x};
        assert(yz / chunks_y < levels::chunk_axis_count(spec.dimensions.z(), side));

        using UnsignedCoord = Vector<std::uint32_t, 3>;
        UnsignedCoord const chunk{index % chunks_x, yz % chunks_y, yz / chunks_y};
        auto const first_cell{chunk * side};
        auto const end_cell{component_min(first_cell + side, UnsignedCoord{spec.dimensions})};
        return {to_cell_min(spec, CellCoord{first_cell}), to_cell_min(spec, CellCoord{end_cell})};
    }

    CollisionGridSpec spec;
    std::span<std::uint32_t const> dynamic_indices;
    std::span<std::uint32_t const> static_indices;
};
}
