#include <ioj/presentation/observer_camera.h>

#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/presentation/level_presentation_systems.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>
#include <vector>

namespace ioj::presentation {
void LevelPresentationSystems::initialize_camera(levels::LevelDefinition const& definition,
                                                 levels::LaunchOptions const& options,
                                                 float const speed) {
    if (auto const& view{options.observer_camera}) {
        observer_camera_ = {
            {.rotation = to_quaternion(Rotator3d{view->orientation}), .location = view->position},
            speed};
        return;
    }

    auto const& camera{definition.camera()};
    assert(camera);
    std::vector<Vector3f> positions;
    positions.reserve(camera->target_entity_ids.size());
    for (auto const& id : camera->target_entity_ids) {
        positions.push_back(definition.entity(id).position);
    }
    auto const pose{
        make_observer_camera_transform(positions, camera->offset_direction, camera->distance)};
    assert(pose);
    observer_camera_ = {pose->transform, speed};
}

void ObserverCamera::advance(ObserverInput const& input, double const seconds) {
    speed = input.speed;
    if (input.yaw != 0.f || input.pitch != 0.f) {
        auto angles{transform.rotator()};
        auto pitch{std::remainder(angles.pitch + input.pitch, 360.0)};
        if (pitch <= -180.0) {
            pitch += 360.0;
        }
        angles.pitch = std::clamp(pitch, -89.0, 89.0);
        angles.yaw += input.yaw;
        angles.roll = 0.0;
        transform.rotation = to_quaternion(angles);
    }

    auto planar{transform.transform_vector_no_scale({input.forward, input.right, 0.f})};
    auto const squared{size_squared(planar)};
    if (squared > 1.f) {
        planar /= std::sqrt(squared);
    }
    planar.z() += input.up;
    transform.location += planar * static_cast<float>(static_cast<double>(speed) * seconds);
}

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
