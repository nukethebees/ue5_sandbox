#pragma once

#include "ioj/math_types.h"
#include "ioj/rotator_types.h"
#include <ioj/rotator3d.h>

namespace ioj {

[[nodiscard]] auto forward_direction(Rotator3f rotation) noexcept -> Vector3f;
[[nodiscard]] auto to_quaternion(Rotator3f rotation) noexcept -> Quaternion4f;
[[nodiscard]] auto direction_to_rotation(Vector3f direction) noexcept -> Rotator3f;
// +X forward, zero roll. At a vertical pole yaw is zero.
[[nodiscard]] auto quaternion_from_forward(Vector3f unit_direction) noexcept -> Quaternion4f;
[[nodiscard]] auto slerp_shortest(Quaternion4f current,
                                  Quaternion4f desired,
                                  float fraction) noexcept -> Quaternion4f;
}
