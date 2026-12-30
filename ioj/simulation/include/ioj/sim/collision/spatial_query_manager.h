#pragma once
#include <ioj/frame_array.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/sim/collision/collision_data.h>
#include <ioj/sim/collision/collision_projections.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/overlap_response_config.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/vector_value_math.h>
#include <ioj/vector_views.h>
#include <ioj/virtual_array.h>
#include <ioj/world_aabb.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
using OverlapEntryCount = std::uint32_t;
using EntityAabbRow = std::uint32_t;

[[nodiscard]] auto to_cell_coord(float value, float cell_dimension, int grid_dimension) noexcept
    -> int;
[[nodiscard]] auto to_cell_coord(CollisionGridSpec spec, Vector3f position) noexcept -> CellCoord;
[[nodiscard]] auto to_cell_coord_bounds(CollisionGridSpec spec,
                                        Vector3f min_point,
                                        Vector3f max_point) noexcept -> CellCoordBounds;
[[nodiscard]] auto to_cell_min(int coordinate, float cell_dimension, int grid_dimension) noexcept
    -> float;

struct EntityTables;

struct CollisionInitData {
    EntityAABBs entity_bounds{};
    ValidCollisionGridSpec grid_spec{{{400, 400, 5}, {5000.f, 5000.f, 20000.f}}};
    OverlapResponseConfig overlap_response{};
};

// Thinking and pre-movement Action use the last published grid. Traces and sweeps
// can hit retired bounds until the post-movement rebuild publishes new spawns.
// Range queries resolve live IDs against current rows before reading locations.
struct SpatialQueryManager {
  public:
    /* **************************************** */
    // Construction and setup
    /* **************************************** */
    SpatialQueryManager(ValidCollisionGridSpec spec,
                        EntityAABBs const& entity_bounds,
                        std::pmr::memory_resource& memory = *std::pmr::get_default_resource());
    SpatialQueryManager(SpatialQueryManager const&) = delete;
    SpatialQueryManager(SpatialQueryManager&&) = delete;
    auto operator=(SpatialQueryManager const&) -> SpatialQueryManager& = delete;
    auto operator=(SpatialQueryManager&&) -> SpatialQueryManager& = delete;

    auto grid_spec() const noexcept -> CollisionGridSpec { return spec_.get(); }

    /* **************************************** */
    // Batched line queries
    /* **************************************** */
    // Misses invalidate the entity ID and leave the corresponding location unwritten.
    void trace_closest_lines(EntityTables const* tables,
                             Vec3fView<true> start_locations,
                             Vec3fView<true> end_locations,
                             Vec3fView<false> hit_locations,
                             std::span<EntityId> hit_entities) const;
    void sweep_closest_aabbs(Vec3fView<true> start_locations,
                             Vec3fView<true> end_locations,
                             Vector3f moving_half_extent,
                             Vec3fView<false> hit_locations,
                             std::span<EntityId> hit_entities) const;

    /* **************************************** */
    // Scalar and entity queries
    /* **************************************** */
    auto collect_non_team_entities_in_range(EntityTables const& tables,
                                            Vector3f const& origin,
                                            Team team,
                                            float radius,
                                            std::span<EntityId> out_entities) const
        -> std::uint32_t;
    auto collect_entities_of_type_in_range(EntityTables const& tables,
                                           Vector3f const& origin,
                                           EntityType entity_type,
                                           float radius,
                                           EntityId ignored_entity,
                                           std::span<EntityId> out_entities) const -> std::uint32_t;
    void are_spheres_in_bounds(Vec3fView<true> centres,
                               float radius,
                               std::span<SphereInBoundsResult> out_results) const noexcept;
    auto local_entity_bounds() const noexcept -> EntityAABBs const& { return entity_aabbs_; }
    void for_each_entity_intersecting_sphere(Vector3f origin, float radius, auto visit) const
        noexcept(noexcept(visit(entities_[0]))) {
        auto const spec{spec_.get()};
        Vector3f const extent{radius, radius, radius};
        auto const [lower, upper]{to_cell_coord_bounds(spec, origin - extent, origin + extent)};
        auto const first{component_max(lower, CellCoord{})};
        auto const last{component_min(upper, spec.dimensions - 1)};
        auto const mins{min_points(aabbs_)};
        auto const maxs{max_points(aabbs_)};
        auto const dimensions{spec.dimensions};
        auto const stride{dimensions.x()};
        auto const plane{stride * dimensions.y()};
        auto const max_x{last.x()};
        auto const max_y{last.y()};
        auto const max_z{last.z()};
        for (auto z{first.z()}; z <= max_z; ++z) {
            for (auto y{first.y()}; y <= max_y; ++y) {
                for (auto x{first.x()}; x <= max_x; ++x) {
                    auto const cell{static_cast<std::size_t>(x + y * stride + z * plane)};
                    auto const begin{cell_offsets_[cell]};
                    auto const end{begin + cell_counts_[cell]};
                    for (auto row{begin}; row < end; ++row) {
                        auto const index{static_cast<std::uint32_t>(row)};
                        auto const minimum{mins[index]};
                        auto const nearest{
                            component_min(component_max(origin, minimum), maxs[index])};
                        // Visit a spanning box only in the first cell shared with the query.
                        if (size_squared(origin - nearest) <= radius * radius &&
                            component_max(first, to_cell_coord(spec, minimum)) ==
                                CellCoord{x, y, z}) {
                            visit(entities_[index]);
                        }
                    }
                }
            }
        }
    }
    auto entity_type_radius(EntityType entity_type) const noexcept -> float;
    auto entity_type_radii() const noexcept -> EntityTypeRadii const&;

    /* **************************************** */
    // Collision and spatial-index lifecycle
    /* **************************************** */
    void refresh_spatial_index(EntityTables const& tables);
    // Counts follow the row order of entity_collision_bounds().
    void detect_overlaps(FrameArray<OverlapEntryCount>& counts) const;
    // The last rebuild may include entities removed later in Resolution.
    auto entity_collision_bounds() const noexcept -> EntityCellData const&;
  private:
    using CellEntryOffset = std::uint32_t;
    using CellEntryCount = std::uint16_t;

    /* **************************************** */
    // Tracing
    /* **************************************** */
    enum class TraceKind : std::uint8_t {
        Line,
        Sweep,
    };

    template <TraceKind Kind>
    void trace_aabbs_impl(Vec3fView<true> start_locations,
                          Vec3fView<true> end_locations,
                          Vec3fView<false> hit_locations,
                          std::span<EntityId> hit_entities,
                          Vector3f moving_half_extent,
                          EntityTables const* tables) const;

    template <typename IncludeEntity>
    auto collect_entities_in_range(EntityTables const& tables,
                                   Vector3f origin,
                                   float radius,
                                   std::span<EntityId> out_entities,
                                   IncludeEntity&& include_entity) const
        noexcept(noexcept(!include_entity(entities_[0]))) -> std::uint32_t;
    auto cell_entities(CellCoord cell_coord) const noexcept -> std::span<EntityId const>;

    /* **************************************** */
    // Entity grid and overlaps
    /* **************************************** */
    void write_entity_bounds(EntityId id, WorldAabb bounds);

    auto count_overlaps(WorldAabb const& query_bounds,
                        CellCoordBounds cells,
                        EntityId ignored_entity) const noexcept -> OverlapEntryCount;

    /* **************************************** */
    // Grid spec and entity bounds
    /* **************************************** */
    ValidCollisionGridSpec const spec_;

    EntityAABBs entity_aabbs_;
    EntityTypeRadii entity_radii_{};

    /* **************************************** */
    // Entity grid
    /* **************************************** */
    std::pmr::vector<CellEntryOffset> cell_offsets_;
    std::pmr::vector<CellEntryCount> cell_counts_;
    VirtualArray<CellIndex> non_empty_cell_indices_;

    VirtualArray<EntityId> entities_;
    WorldAabbs aabbs_;

    EntityCellData entity_cell_data_;
};
}
