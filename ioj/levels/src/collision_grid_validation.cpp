#include "validation.h"
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/require.h>

namespace ioj::levels::detail {
auto validate_collision_grid(sim::OverlapResponseConfig const& grid)
    -> sim::ValidCollisionGridSpec {
    auto const spec{sim::try_make_grid_spec(grid.level_size, grid.cell_size)};
    require(spec.has_value(), sim::collision_grid_spec_policy.message);
    return *spec;
}
}
