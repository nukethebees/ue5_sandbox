#pragma once

#include <ioj/sim/collision/collision_grid_spec.h>

#include <CoreMinimal.h>

class FPrimitiveDrawInterface;

namespace ioj {
struct FCollisionOverlayVisibility {
    auto any() const -> bool { return grid || bounds || world_bounds; }

    bool grid{};
    bool bounds{};
    bool world_bounds{};
};

struct FCollisionGridLine {
    FVector start;
    FVector end;
};

SPACEGAMEPRESENTATION_API auto make_collision_grid_lines(sim::collision::CollisionGridSpec grid,
                                                         int32 max_divisions_per_axis,
                                                         FCollisionOverlayVisibility visibility)
    -> TArray<FCollisionGridLine>;
SPACEGAMEPRESENTATION_API void draw_collision_grid_lines(FPrimitiveDrawInterface& pdi,
                                                         TConstArrayView<FCollisionGridLine> lines,
                                                         FLinearColor colour,
                                                         float thickness,
                                                         uint8 depth_priority);
}
