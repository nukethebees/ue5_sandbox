#include <ioj/presentation/observer_camera.h>

#include <cmath>
#include <numbers>

namespace ioj::presentation {
auto make_observer_camera_transform(std::span<Vector3f const> const target_positions,
                                    Vector3f const offset_direction,
                                    double const distance)
    -> std::optional<ObserverCameraTransform> {
    if (target_positions.empty() || !is_finite(offset_direction) || !std::isfinite(distance) ||
        distance <= 0.0) {
        return std::nullopt;
    }
    auto const direction_length{
        std::hypot(offset_direction.x(), offset_direction.y(), offset_direction.z())};
    if (!std::isfinite(direction_length) || direction_length <= 1.e-4) {
        return std::nullopt;
    }

    Vector3f focus;
    auto const count{static_cast<float>(target_positions.size())};
    for (auto const position : target_positions) {
        if (!is_finite(position)) {
            return std::nullopt;
        }
        focus += position / count;
    }
    auto const direction{offset_direction / direction_length};
    auto const position{focus + direction * static_cast<float>(distance)};
    if (!is_finite(focus) || !is_finite(position)) {
        return std::nullopt;
    }
    auto const forward{-direction};
    constexpr auto degrees_per_radian{180.0 / std::numbers::pi};
    Rotator3d const rotation{std::atan2(forward.z(), std::hypot(forward.x(), forward.y())) *
                                 degrees_per_radian,
                             std::atan2(forward.y(), forward.x()) * degrees_per_radian,
                             0.0};
    return ObserverCameraTransform{focus,
                                   {.rotation = to_quaternion(rotation), .location = position}};
}
}
