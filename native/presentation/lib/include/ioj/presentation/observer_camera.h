#pragma once

#include <ioj/transform3f.h>

#include <optional>
#include <span>

namespace ioj::presentation {
struct ObserverCameraTransform {
    Vector3f focus;
    Transform3f transform;
};

// Invalid or empty targets, a degenerate offset, or nonpositive distance have no camera.
auto make_observer_camera_transform(std::span<Vector3f const> target_positions,
                                    Vector3f offset_direction,
                                    double distance) -> std::optional<ObserverCameraTransform>;
}
