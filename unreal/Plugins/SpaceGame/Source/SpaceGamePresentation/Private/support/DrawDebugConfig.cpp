#include "SpaceGamePresentation/support/DrawDebugConfig.h"

#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"

#include <SandboxCore/SrgbColourConversion.h>

#include <DrawDebugHelpers.h>

namespace ioj {
void FDrawDebugConfig::draw_line(FVector const& start, FVector const& end) const {
    if (!check_world_valid()) {
        return;
    }

    DrawDebugLine(world.Get(),
                  start,
                  end,
                  to_unreal(style.colour),
                  style.flags.persistent(),
                  style.lifetime,
                  style.depth_priority,
                  style.line_thickness);
}
void FDrawDebugConfig::draw_sphere(FVector const& start) const {
    if (!check_world_valid()) {
        return;
    }

    DrawDebugSphere(world.Get(),
                    start,
                    style.sphere_radius,
                    style.sphere_segments,
                    to_unreal(style.colour),
                    style.flags.persistent(),
                    style.lifetime,
                    style.depth_priority,
                    style.sphere_thickness);
}
void FDrawDebugConfig::draw_string(FVector const& text_location, FString const& msg) const {
    if (!check_world_valid()) {
        return;
    }

    DrawDebugString(world.Get(),
                    text_location,
                    msg,
                    nullptr,
                    to_unreal(style.colour),
                    style.lifetime,
                    style.flags.text_draw_shadow(),
                    style.font_scale);
}

auto FDrawDebugConfig::check_world_valid() const -> bool {
    if (world.IsValid()) {
        return true;
    }

    UE_LOG(LogSandbox, Warning, TEXT("world is invalid"));

    return false;
}

} // namespace ioj
