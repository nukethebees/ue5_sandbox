#pragma once

#include "app/application_errors.h"
#include <ioj/vector.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <vector>

namespace ioj {
struct MeshGeometry {
    std::vector<Vector3f> positions;
    std::vector<std::uint32_t> indices;
    std::vector<Vector3f> triangle_normals;
};

[[nodiscard]] auto compute_triangle_normals(MeshGeometry& mesh) -> bool;
[[nodiscard]] auto load_mesh(std::filesystem::path const& path, ApplicationErrors& errors)
    -> std::expected<MeshGeometry, ErrorHandle>;
}
