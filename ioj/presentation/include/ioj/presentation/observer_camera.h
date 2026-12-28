#pragma once

#include <ioj/input/observer_input.h>
#include <ioj/rigid_transform3f.h>

#include <optional>
#include <span>

namespace ioj::levels {
class LevelDefinition;
struct LaunchOptions;
}

namespace ioj::presentation {
struct ObserverCamera {
    void advance(ObserverInput const& input, double seconds);

    RigidTransform3f transform{};
    float speed{};
};

auto make_observer_camera(levels::LevelDefinition const& definition,
                          levels::LaunchOptions const& options,
                          float speed) -> std::optional<ObserverCamera>;

struct ObserverCameraTransform {
    Vector3f focus;
    RigidTransform3f transform;
};

// Invalid or empty targets, a degenerate offset, or nonpositive distance have no camera.
auto make_observer_camera_transform(std::span<Vector3f const> target_positions,
                                    Vector3f offset_direction,
                                    double distance) -> std::optional<ObserverCameraTransform>;
}
