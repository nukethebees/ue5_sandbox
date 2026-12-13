#include <ioj/transform3f.h>

#include <array>
#include <cmath>

namespace ioj {
auto Transform3f::operator*(Transform3f const& parent) const -> Transform3f {
    Transform3f result{parent.rotation * rotation,
                       rotate_vector(parent.rotation, parent.scale * location) + parent.location,
                       scale * parent.scale};
    if (scale.x() >= 0.0f && scale.y() >= 0.0f && scale.z() >= 0.0f && parent.scale.x() >= 0.0f &&
        parent.scale.y() >= 0.0f && parent.scale.z() >= 0.0f) {
        return result;
    }

    std::array<Vector3f, 3> axes{Vector3f{scale.x(), 0.0f, 0.0f},
                                 Vector3f{0.0f, scale.y(), 0.0f},
                                 Vector3f{0.0f, 0.0f, scale.z()}};
    std::array const signs{result.scale.x() < 0.0f ? -1.0f : 1.0f,
                           result.scale.y() < 0.0f ? -1.0f : 1.0f,
                           result.scale.z() < 0.0f ? -1.0f : 1.0f};
    auto const axis_count{axes.size()};
    for (std::size_t i{}; i < axis_count; ++i) {
        auto& axis{axes[i]};
        axis = rotate_vector(parent.rotation, parent.scale * rotate_vector(rotation, axis));
        auto const squared{size_squared(axis)};
        axis = axis * (squared > 1.e-8 ? signs[i] / std::sqrt(squared) : signs[i]);
        if (std::abs(axis.x()) <= 1.e-4 && std::abs(axis.y()) <= 1.e-4 &&
            std::abs(axis.z()) <= 1.e-4) {
            result.rotation = {};
            return result;
        }
    }

    // The columns are the transformed local axes, with scale and reflections removed.
    float const matrix[3][3]{{axes[0].x(), axes[1].x(), axes[2].x()},
                             {axes[0].y(), axes[1].y(), axes[2].y()},
                             {axes[0].z(), axes[1].z(), axes[2].z()}};
    auto const trace{matrix[0][0] + matrix[1][1] + matrix[2][2]};
    if (trace > 0.0f) {
        auto const inverse_root{1.0f / std::sqrt(trace + 1.0f)};
        auto const half_inverse_root{0.5f * inverse_root};
        result.rotation = {(matrix[2][1] - matrix[1][2]) * half_inverse_root,
                           (matrix[0][2] - matrix[2][0]) * half_inverse_root,
                           (matrix[1][0] - matrix[0][1]) * half_inverse_root,
                           0.5f / inverse_root};
    } else {
        std::size_t i{matrix[1][1] > matrix[0][0] ? 1u : 0u};
        if (matrix[2][2] > matrix[i][i]) {
            i = 2;
        }
        auto const j{(i + 1) % 3};
        auto const k{(j + 1) % 3};
        auto const root{std::sqrt(matrix[i][i] - matrix[j][j] - matrix[k][k] + 1.0f)};
        auto const factor{0.5f / root};
        std::array<float, 3> xyz{};
        xyz[i] = 0.5f * root;
        xyz[j] = (matrix[j][i] + matrix[i][j]) * factor;
        xyz[k] = (matrix[k][i] + matrix[i][k]) * factor;
        result.rotation = {xyz[0], xyz[1], xyz[2], (matrix[k][j] - matrix[j][k]) * factor};
    }
    normalize(result.rotation);
    return result;
}
}
