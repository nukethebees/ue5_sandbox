#include <ioj/rotator3d.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ioj {
auto to_quaternion(Rotator3d const rotation) noexcept -> Quaternion4d {
    auto const half_radians{std::numbers::pi / 360.0};
    auto const pitch{std::fmod(rotation.pitch, 360.0) * half_radians};
    auto const yaw{std::fmod(rotation.yaw, 360.0) * half_radians};
    auto const roll{std::fmod(rotation.roll, 360.0) * half_radians};
    auto const sp{std::sin(pitch)};
    auto const cp{std::cos(pitch)};
    auto const sy{std::sin(yaw)};
    auto const cy{std::cos(yaw)};
    auto const sr{std::sin(roll)};
    auto const cr{std::cos(roll)};
    return {cr * sp * sy - sr * cp * cy,
            -cr * sp * cy - sr * cp * sy,
            cr * cp * sy - sr * sp * cy,
            cr * cp * cy + sr * sp * sy};
}
template <typename T>
static auto quaternion_to_rotator(Quaternion<T> const q) noexcept -> Rotator<T> {
    auto const degrees{T{180} / std::numbers::pi_v<T>};
    auto const singularity{q.z() * q.x() - q.w() * q.y()};
    if (std::abs(singularity) > static_cast<T>(0.4999995)) {
        auto yaw{std::fmod((singularity < 0 ? T{-2} : T{2}) * std::atan2(q.x(), q.w()) * degrees,
                           T{360})};
        if (yaw < 0) {
            yaw += T{360};
        }
        if (yaw > 180) {
            yaw -= T{360};
        }
        return {singularity < 0 ? T{-90} : T{90}, yaw, T{0}};
    }
    return {std::asin(std::clamp(T{2} * singularity, T{-1}, T{1})) * degrees,
            std::atan2(T{2} * (q.w() * q.z() + q.x() * q.y()),
                       T{1} - T{2} * (q.y() * q.y() + q.z() * q.z())) *
                degrees,
            std::atan2(T{-2} * (q.w() * q.x() + q.y() * q.z()),
                       T{1} - T{2} * (q.x() * q.x() + q.y() * q.y())) *
                degrees};
}
auto to_rotator(Quaternion4f const q) noexcept -> Rotator3f {
    return quaternion_to_rotator(q);
}
auto to_rotator(Quaternion4d const q) noexcept -> Rotator3d {
    return quaternion_to_rotator(q);
}
}
