#pragma once

#include <ioj/math_types.h>
#include <ioj/rotator3d.h>

namespace ioj {
struct RigidTransform3f {
    auto operator==(RigidTransform3f const&) const -> bool = default;

    auto operator*(RigidTransform3f const& parent) const noexcept -> RigidTransform3f {
        return {parent.rotation * rotation,
                rotate_vector(parent.rotation, location) + parent.location};
    }

    auto rotator() const noexcept -> Rotator3d { return to_rotator(rotation); }

    auto forward() const noexcept -> Vector3f {
        return rotate_vector(rotation, {1.0f, 0.0f, 0.0f});
    }

    auto transform_vector(Vector3f const value) const -> Vector3f {
        return rotate_vector(rotation, value);
    }

    Quaternion4f rotation{};
    Vector3f location{};
};

}
