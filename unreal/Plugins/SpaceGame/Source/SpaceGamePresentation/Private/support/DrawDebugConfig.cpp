#include "SpaceGamePresentation/support/DrawDebugConfig.h"

#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"

#include <DrawDebugHelpers.h>

namespace ioj {
void FDrawDebugConfig::draw_line(FVector const& start, FVector const& end) const {
    if (!check_world_valid()) {
        return;
    }

    DrawDebugLine(world.Get(),
                  start,
                  end,
                  line_colour.Get(colour),
                  persistent,
                  lifetime,
                  depth_priority,
                  line_thickness.Get(thickness));
}
void FDrawDebugConfig::draw_sphere(FVector const& start) const {
    if (!check_world_valid()) {
        return;
    }

    DrawDebugSphere(world.Get(),
                    start,
                    sphere_radius,
                    sphere_segments.Get(segments),
                    sphere_colour.Get(colour),
                    persistent,
                    lifetime,
                    depth_priority,
                    thickness);
}
void FDrawDebugConfig::draw_string(FVector const& text_location, FString const& msg) const {
    if (!check_world_valid()) {
        return;
    }

    DrawDebugString(world.Get(),
                    text_location,
                    msg,
                    nullptr,
                    text_colour.Get(colour),
                    lifetime,
                    text_draw_shadow,
                    font_scale);
}

auto FDrawDebugConfig::check_world_valid() const -> bool {
    if (world.IsValid()) {
        return true;
    }

    UE_LOG(LogSandbox, Warning, TEXT("world is invalid"));

    return false;
}

} // namespace ioj
