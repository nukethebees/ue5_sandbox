#include "validation.h"
#include <ioj/levels/collision_grid_geometry.h>

namespace ioj::levels::detail {
auto validate_collision_grid(sim::OverlapResponseConfig const& grid, Diagnostics& result)
    -> std::optional<sim::collision::ValidCollisionGridSpec> {
    if (auto spec{sim::collision::try_make_grid_spec(grid.level_size, grid.cell_size)}) {
        return spec;
    }
    auto const valid_level_size{is_positive_finite(grid.level_size)};
    if (!valid_level_size) {
        result.emplace_back(DiagnosticCode::InvalidLevelSize,
                            "level.settings.collision-grid.level-size",
                            "Collision-grid level size must be finite and greater than zero");
    }
    auto const valid_cell_size{is_positive_finite(grid.cell_size)};
    if (!valid_cell_size) {
        result.emplace_back(DiagnosticCode::InvalidGridCellSize,
                            "level.settings.collision-grid.cell-size",
                            "Collision-grid cell size must be finite and greater than zero");
    }
    if (valid_level_size && valid_cell_size) {
        result.emplace_back(DiagnosticCode::InvalidGridDimensions,
                            "level.settings.collision-grid",
                            sim::collision::collision_grid_spec_policy.message);
    }
    return std::nullopt;
}
}
