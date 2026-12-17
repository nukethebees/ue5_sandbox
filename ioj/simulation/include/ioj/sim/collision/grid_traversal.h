#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/math_types.h>
#include <ioj/sim/collision/cell_coord.h>

#include <limits>

namespace ioj::sim::collision {
class GridTraversal {
  public:
    GridTraversal() noexcept = default;
    [[nodiscard]] static auto create(ValidCollisionGridSpec spec,
                                     Vector3f start,
                                     Vector3f end,
                                     GridTraversal& result) noexcept -> bool;
    [[nodiscard]] auto current_cell() const noexcept -> CellCoord;
    [[nodiscard]] auto advance() noexcept -> bool;
  private:
    static constexpr float no_axis_crossing_t{std::numeric_limits<float>::infinity()};

    CellCoord current_cell_;
    CellCoord dimensions_;
    CellCoord steps_;
    Vector3f next_t_;
    Vector3f t_deltas_;
};
}
