#include "ioj/rotator_math.h"

#include "ioj/trigonometry.h"
#include "ioj/vector_math.h"

#include <cmath>
#include <numbers>

namespace ioj {
auto direction_to_rotation(Vector3f const direction) noexcept -> Rotator3f {
    Rotator3f rotation{};
    native_math::to_rotations(&rotation.pitch,
                              &rotation.yaw,
                              &rotation.roll,
                              &direction.x(),
                              &direction.y(),
                              &direction.z(),
                              1);
    return rotation;
}

auto quaternion_from_forward(Vector3f const unit_direction) noexcept -> Quaternion4f {
    auto const x{unit_direction.x()};
    auto const y{unit_direction.y()};
    auto const horizontal{std::sqrt(x * x + y * y)};
    auto const cos_half_pitch{std::sqrt(0.5f * (1.f + horizontal))};
    auto const sin_half_pitch{unit_direction.z() / (2.f * cos_half_pitch)};

    float cos_half_yaw{1.f};
    float sin_half_yaw{};
    if (horizontal > 0.f) {
        // Compute the larger half-angle component first to avoid cancellation near 0 and 180
        // degrees.
        auto const major{std::sqrt(0.5f * (1.f + std::abs(x) / horizontal))};
        auto const minor{(std::abs(y) / horizontal) / (2.f * major)};
        cos_half_yaw = x >= 0.f ? major : minor;
        sin_half_yaw = std::copysign(x >= 0.f ? minor : major, y);
    }

    return {sin_half_pitch * sin_half_yaw,
            -sin_half_pitch * cos_half_yaw,
            cos_half_pitch * sin_half_yaw,
            cos_half_pitch * cos_half_yaw};
}

auto slerp_shortest(Quaternion4f const current, Quaternion4f desired, float const fraction) noexcept
    -> Quaternion4f {
    auto cosine{dot(current, desired)};
    if (cosine < 0.f) {
        desired = desired * -1.f;
        cosine = -cosine;
    }
    if (cosine > 0.9995f) {
        return normalized(Quaternion4f{current.components +
                                       (desired.components - current.components) * fraction});
    }

    auto const angle{std::acos(cosine)};
    auto const sine{std::sqrt(1.f - cosine * cosine)};
    auto const current_weight{std::sin((1.f - fraction) * angle) / sine};
    auto const desired_weight{std::sin(fraction * angle) / sine};
    return Quaternion4f{current.components * current_weight + desired.components * desired_weight};
}

auto to_quaternion(Rotator3f const rotation) noexcept -> Quaternion4f {
    constexpr float half_radians_per_degree{std::numbers::pi_v<float> / 360.f};
    float sp{};
    float cp{};
    float sy{};
    float cy{};
    float sr{};
    float cr{};
    native_math::sin_cos(std::fmod(rotation.pitch, 360.f) * half_radians_per_degree, sp, cp);
    native_math::sin_cos(std::fmod(rotation.yaw, 360.f) * half_radians_per_degree, sy, cy);
    native_math::sin_cos(std::fmod(rotation.roll, 360.f) * half_radians_per_degree, sr, cr);
    return Quaternion4f{cr * sp * sy - sr * cp * cy,
                        -cr * sp * cy - sr * cp * sy,
                        cr * cp * sy - sr * sp * cy,
                        cr * cp * cy + sr * sp * sy};
}

auto forward_direction(Rotator3f const rotation) noexcept -> Vector3f {
    constexpr float radians_per_degree{std::numbers::pi_v<float> / 180.f};
    float sin_pitch{};
    float cos_pitch{};
    float sin_yaw{};
    float cos_yaw{};
    native_math::sin_cos(
        std::fmod(rotation.pitch, 360.f) * radians_per_degree, sin_pitch, cos_pitch);
    native_math::sin_cos(std::fmod(rotation.yaw, 360.f) * radians_per_degree, sin_yaw, cos_yaw);
    return Vector3f{cos_pitch * cos_yaw, cos_pitch * sin_yaw, sin_pitch};
}
}
