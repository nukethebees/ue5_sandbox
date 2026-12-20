#pragma once
#include <ioj/frame_array.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/sim/collision/collision_data.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/overlap_response_config.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/vector_value_math.h>
#include <ioj/vectors3f.h>
#include <ioj/world_aabb.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::collision {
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
} // namespace ioj::sim::collision

namespace ioj::sim {
struct EntityTables;

struct CollisionInitData {
    collision::EntityAABBs entity_bounds{};
    collision::WorldAabbs static_bounds{};
    collision::ValidCollisionGridSpec grid_spec{{{400, 400, 5}, {5000.f, 5000.f, 20000.f}}};
    OverlapResponseConfig overlap_response{};
};

// Thinking and pre-movement Action use the last published grid. Traces and sweeps
// can hit retired bounds until the post-movement rebuild publishes new spawns.
// Range queries resolve live IDs against current rows before reading motion views.
struct SpatialQueryManager {
  public:
    /* **************************************** */
    // Construction and setup
    /* **************************************** */
    SpatialQueryManager(collision::ValidCollisionGridSpec spec,
                        collision::EntityAABBs const& entity_bounds,
                        std::pmr::memory_resource& memory = *std::pmr::get_default_resource());
    SpatialQueryManager(SpatialQueryManager const&) = delete;
    SpatialQueryManager(SpatialQueryManager&&) = delete;
    auto operator=(SpatialQueryManager const&) -> SpatialQueryManager& = delete;
    auto operator=(SpatialQueryManager&&) -> SpatialQueryManager& = delete;

    auto grid_spec() const noexcept -> collision::CollisionGridSpec { return spec_.get(); }

    /* **************************************** */
    // Batched line queries
    /* **************************************** */
    void trace_closest_lines(EntityTables const* tables,
                             vectors3f::ConstView start_locations,
                             vectors3f::ConstView end_locations,
                             TraceHits::CompactView out_hits) const;
    void sweep_closest_aabbs(vectors3f::ConstView start_locations,
                             vectors3f::ConstView end_locations,
                             Vector3f moving_half_extent,
                             TraceHits::CompactView out_hits) const;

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
    void are_spheres_in_bounds(vectors3f::ConstView centres,
                               float radius,
                               std::span<collision::SphereInBoundsResult> out_results) const;
    auto local_entity_bounds() const noexcept -> collision::EntityAABBs const& {
        return entity_aabbs_;
    }
    void for_each_entity_intersecting_sphere(Vector3f origin, float radius, auto visit) const {
        auto const spec{spec_.get()};
        Vector3f const extent{radius, radius, radius};
        auto const [lower,
                    upper]{collision::to_cell_coord_bounds(spec, origin - extent, origin + extent)};
        auto const first{component_max(lower, collision::CellCoord{})};
        auto const last{component_min(upper, spec.dimensions - 1)};
        auto const bounds{dynamic_aabbs_.const_view()};
        auto const mins{bounds.min_points().resolve()};
        auto const maxs{bounds.max_points().resolve()};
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
                    auto const begin{dynamic_cell_offsets_[cell]};
                    auto const end{begin + dynamic_cell_counts_[cell]};
                    for (auto row{begin}; row < end; ++row) {
                        auto const index{static_cast<std::uint32_t>(row)};
                        auto const minimum{mins[index]};
                        auto const nearest{
                            component_min(component_max(origin, minimum), maxs[index])};
                        // Visit a spanning box only in the first cell shared with the query.
                        if (size_squared(origin - nearest) <= radius * radius &&
                            component_max(first, collision::to_cell_coord(spec, minimum)) ==
                                collision::CellCoord{x, y, z}) {
                            visit(dynamic_entities_[index]);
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
    void set_static_collision(
        collision::WorldAabbs bounds,
        std::pmr::memory_resource& scratch = *std::pmr::get_default_resource());
    void refresh_spatial_index(EntityTables const& tables);
    // Counts follow the row order of entity_collision_bounds().
    void detect_overlaps(FrameArray<collision::OverlapEntryCount>& counts) const;
    // The last rebuild may include entities removed later in Resolution.
    auto entity_collision_bounds() const -> collision::EntityCellData::CompactConstView;
    auto static_collision_bounds() const -> collision::WorldAabbs::CompactConstView;
  private:
    using AabbIndex = std::uint16_t;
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
    void trace_aabbs_impl(vectors3f::ConstView start_locations,
                          vectors3f::ConstView end_locations,
                          TraceHits::CompactView hits,
                          Vector3f moving_half_extent,
                          EntityTables const* tables) const;

    template <typename IncludeEntity>
    auto collect_entities_in_range(EntityTables const& tables,
                                   Vector3f origin,
                                   float radius,
                                   std::span<EntityId> out_entities,
                                   IncludeEntity&& include_entity) const -> std::uint32_t;
    auto cell_entities(collision::CellCoord cell_coord) const -> std::span<EntityId const>;

    /* **************************************** */
    // Static grid
    /* **************************************** */
    [[nodiscard]] auto static_aabb_indices_for_cell(collision::CellIndex cell_index) const noexcept
        -> std::span<AabbIndex const>;

    /* **************************************** */
    // Entity grid and overlaps
    /* **************************************** */
    // Allocate output rows before binding the writer; keep storage fixed until writing finishes.
    void write_entity_bounds(collision::entity_cell_data::View const& output,
                             collision::EntityAabbRow output_row,
                             EntityId id,
                             WorldAabb bounds);

    auto count_overlaps(WorldAabb const& query_bounds,
                        collision::CellCoordBounds cells,
                        EntityId ignored_entity) const -> collision::OverlapEntryCount;

    /* **************************************** */
    // Grid spec and entity bounds
    /* **************************************** */
    collision::ValidCollisionGridSpec const spec_;

    collision::EntityAABBs entity_aabbs_;
    EntityTypeRadii entity_radii_{};

    /* **************************************** */
    // Dynamic entities
    /* **************************************** */
    std::pmr::vector<CellEntryOffset> dynamic_cell_offsets_;
    std::pmr::vector<CellEntryCount> dynamic_cell_counts_;
    std::pmr::vector<collision::CellIndex> dynamic_non_empty_cell_indices_;

    std::pmr::vector<EntityId> dynamic_entities_;
    collision::WorldAabbs dynamic_aabbs_;

    collision::EntityCellData entity_cell_data_;

    /* **************************************** */
    // Static geometry
    /* **************************************** */
    collision::WorldAabbs static_aabbs_;

    std::pmr::vector<std::uint32_t> static_cell_offsets_;
    std::pmr::vector<AabbIndex> static_aabb_indices_;
};
}
