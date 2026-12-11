#pragma once

#include <ioj/math_types.h>
#include <ioj/rotator3d.h>

namespace ioj {
struct Transform3f {
    auto operator==(Transform3f const&) const -> bool = default;

    auto rotator() const -> Rotator3d { return to_rotator(rotation); }
    auto forward() const -> Vector3f { return rotate_vector(rotation, {1.0f, 0.0f, 0.0f}); }
    auto right() const -> Vector3f { return rotate_vector(rotation, {0.0f, 1.0f, 0.0f}); }
    auto transform_vector_no_scale(Vector3f const value) const -> Vector3f {
        return rotate_vector(rotation, value);
    }
    auto inverse_transform_vector_no_scale(Vector3f const value) const -> Vector3f {
        return unrotate_vector(rotation, value);
    }
    auto operator*(Transform3f const& parent) const -> Transform3f;

    Quaternion4f rotation{};
    Vector3f location{};
    Vector3f scale{1.0f, 1.0f, 1.0f};
};

}
