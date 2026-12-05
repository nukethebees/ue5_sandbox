#pragma once

#include <ioj/math_types.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/sim/collision/cell_coord_bounds.h>
#include <ioj/sim/collision/collision_grid_spec.h>

#include <limits>

namespace ioj::sim::collision {
class GridTraversal {
  public:
    GridTraversal() noexcept = default;
    [[nodiscard]] static auto
        create(CollisionGridSpec spec, Vector3f start, Vector3f end, GridTraversal& result) noexcept
        -> bool;
    [[nodiscard]] auto current_cell() const noexcept -> CellCoord;
    [[nodiscard]] auto advance() noexcept -> bool;
    [[nodiscard]] auto skip_chunk(std::uint32_t side) noexcept -> bool;
  private:
    static constexpr double no_axis_crossing_t{std::numeric_limits<double>::infinity()};

    CellCoord current_cell_;
    CellCoord end_cell_;
    CellCoord steps_;
    Vector3d next_t_;
    Vector3d t_deltas_;
};
}
