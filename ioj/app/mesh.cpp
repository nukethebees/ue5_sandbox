#include "app/mesh.h"

#include <ioj/files.h>
#include <ioj/vector_value_math.h>

#include <cgltf.h>

#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <memory>
#include <string_view>
#include <utility>

namespace ioj {
namespace {
using MeshResult = std::expected<void, std::string_view>;

struct MeshTransform {
    Vector3f x;
    Vector3f y;
    Vector3f z;
    Vector3f origin;
};

auto append_primitive(cgltf_primitive const& primitive,
                      MeshTransform const& world,
                      MeshGeometry& mesh) -> MeshResult {
    auto const* positions{cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0)};
    auto const* indices{primitive.indices};
    if (primitive.type != cgltf_primitive_type_triangles || !positions || !indices ||
        positions->type != cgltf_type_vec3 || !positions->buffer_view || !indices->buffer_view ||
        positions->is_sparse || indices->is_sparse || indices->count == 0 ||
        indices->count % 3 != 0 || primitive.has_draco_mesh_compression ||
        positions->buffer_view->has_meshopt_compression ||
        indices->buffer_view->has_meshopt_compression) {
        return std::unexpected{"Expected uncompressed indexed triangles with POSITION"};
    }

    constexpr auto limit{std::numeric_limits<std::uint32_t>::max()};
    auto const base{mesh.positions.size()};
    if (positions->count > limit - base || indices->count > limit - mesh.indices.size()) {
        return std::unexpected{"Mesh exceeds DXR vertex or index count"};
    }

    for (std::size_t i{}; i < positions->count; ++i) {
        float point[3]{};
        if (!cgltf_accessor_read_float(positions, i, point, 3)) {
            return std::unexpected{"Reading POSITION"};
        }

        auto const p{world.x * point[0] + world.y * point[1] + world.z * point[2] + world.origin};
        auto const converted{Vector3f{p.x(), p.z(), p.y()} * 100.f};
        if (!is_finite(converted)) {
            return std::unexpected{"Non-finite transformed POSITION"};
        }
        mesh.positions.push_back(converted);
    }

    // The Y/Z swap reverses winding unless the node already reflects the mesh.
    auto const reverse{dot(cross(world.x, world.y), world.z) >= 0.f};
    for (std::size_t i{}; i < indices->count; i += 3) {
        std::uint32_t triangle[3]{};
        for (std::size_t j{}; j < 3; ++j) {
            auto const index{cgltf_accessor_read_index(indices, i + j)};
            if (index >= positions->count) {
                return std::unexpected{"Triangle index outside POSITION range"};
            }
            triangle[j] = static_cast<std::uint32_t>(base + index);
        }

        if (reverse) {
            std::swap(triangle[1], triangle[2]);
        }
        mesh.indices.insert(mesh.indices.end(), {triangle[0], triangle[1], triangle[2]});
    }

    return {};
}

auto is_collision_mesh(char const* name) -> bool {
    return name && std::string_view{name}.starts_with("UBX_");
}

auto append_node(cgltf_node const& node, MeshGeometry& mesh) -> MeshResult {
    if (node.mesh && !is_collision_mesh(node.name) && !is_collision_mesh(node.mesh->name)) {
        float m[16]{};
        cgltf_node_transform_world(&node, m);
        MeshTransform const world{
            .x = {m[0], m[1], m[2]},
            .y = {m[4], m[5], m[6]},
            .z = {m[8], m[9], m[10]},
            .origin = {m[12], m[13], m[14]},
        };

        for (std::size_t i{}; i < node.mesh->primitives_count; ++i) {
            auto const result{append_primitive(node.mesh->primitives[i], world, mesh)};
            if (!result) {
                return result;
            }
        }
    }

    for (std::size_t i{}; i < node.children_count; ++i) {
        auto const result{append_node(*node.children[i], mesh)};
        if (!result) {
            return result;
        }
    }

    return {};
}
}

auto compute_triangle_normals(MeshGeometry& mesh) -> bool {
    auto const count{mesh.indices.size()};
    if (count % 3 != 0) {
        return false;
    }

    mesh.triangle_normals.clear();
    mesh.triangle_normals.reserve(count / 3);
    auto const& positions{mesh.positions};
    for (std::size_t i{}; i < count; i += 3) {
        auto const a{mesh.indices[i]};
        auto const b{mesh.indices[i + 1]};
        auto const c{mesh.indices[i + 2]};
        if (a >= positions.size() || b >= positions.size() || c >= positions.size()) {
            return false;
        }

        auto const normal{cross(positions[b] - positions[a], positions[c] - positions[a])};
        auto const squared{size_squared(normal)};
        if (!std::isfinite(squared) || squared <= 0.f) {
            return false;
        }
        mesh.triangle_normals.push_back(normalized(normal));
    }

    return true;
}

auto load_mesh(std::filesystem::path const& path, ApplicationErrors& errors)
    -> std::expected<MeshGeometry, ErrorHandle> {
    auto const fail = [&](std::string_view operation) {
        return std::unexpected{errors.add(ApplicationError::Render,
                                          std::format("{}: {}", operation, path_to_utf8(path)))};
    };

    auto const bytes{read_file(path)};
    if (!bytes) {
        return fail(std::format("Reading GLB ({})", bytes.error().system_error.message()));
    }

    cgltf_options options{};
    options.type = cgltf_file_type_glb;
    cgltf_data* parsed{};
    if (cgltf_parse(&options, bytes->data(), bytes->size(), &parsed) != cgltf_result_success) {
        return fail("Parsing GLB");
    }

    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> const data{parsed, cgltf_free};
    if (!data->bin || data->buffers_count != 1 || data->buffers[0].uri) {
        return fail("Expected an embedded GLB buffer");
    }
    if (cgltf_load_buffers(&options, data.get(), nullptr) != cgltf_result_success) {
        return fail("Loading embedded GLB buffer");
    }
    if (cgltf_validate(data.get()) != cgltf_result_success) {
        return fail("Validating GLB");
    }
    if (!data->scene) {
        return fail("Missing default GLB scene");
    }

    MeshGeometry mesh;
    for (std::size_t i{}; i < data->scene->nodes_count; ++i) {
        auto const result{append_node(*data->scene->nodes[i], mesh)};
        if (!result) {
            return fail(result.error());
        }
    }

    if (mesh.indices.empty()) {
        return fail("No visible triangles in default GLB scene");
    }
    if (!compute_triangle_normals(mesh)) {
        return fail("Computing normals for invalid or degenerate triangles");
    }

    return mesh;
}
}
