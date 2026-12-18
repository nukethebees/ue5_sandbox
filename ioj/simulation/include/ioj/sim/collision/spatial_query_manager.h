#pragma once
#include <ioj/frame_array.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/collision/collision_grid_entity_storage.h>
#include <ioj/sim/collision/collision_grid_static_storage.h>
#include <ioj/sim/collision/collision_types.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/entity_overlaps.h>
#include <ioj/sim/collision/line_traces.h>
#include <ioj/sim/collision/query_result_types.h>
#include <ioj/sim/collision/trace_entity_filter.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/vector_value_math.h>
#include <ioj/world_aabb.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct EntityRuns;
struct EntityTables;
struct LineTraceBatch;
struct PlayerSpatialData;
}

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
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
    void trace_line_of_sight(vectors3f::ConstView start_locations,
                             vectors3f::ConstView end_locations,
                             std::span<EntityId> out_entity_ids,
                             FrameMemoryResource* scratch_resource) const;
    void has_line_of_sight_to_targets(Vector3f const& start_location,
                                      vectors3f::ConstView end_locations,
                                      std::span<EntityId const> targets,
                                      std::span<LineQueryResult> has_los,
                                      FrameMemoryResource* scratch_resource) const;
    void have_clear_lines(vectors3f::ConstView start_locations,
                          vectors3f::ConstView end_locations,
                          std::span<LineQueryResult> clear_lines,
                          FrameMemoryResource* scratch_resource,
                          std::span<EntityId const> ignored_entities = {}) const;
    void trace_closest_lines(EntityTables const* tables,
                             EntityId player_id,
                             vectors3f::ConstView start_locations,
                             vectors3f::ConstView end_locations,
                             TraceHits::CompactView out_hits,
                             std::span<EntityId const> ignored_entities = {}) const;
    void sweep_closest_aabbs(
        vectors3f::ConstView start_locations,
        vectors3f::ConstView end_locations,
        Vector3f moving_half_extent,
        TraceHits::CompactView out_hits,
        std::span<EntityId const> ignored_entities = {},
        collision::TraceEntityFilter entity_filter = collision::TraceEntityFilter::None) const;

    /* **************************************** */
    // Scalar and entity queries
    /* **************************************** */
    auto collect_non_team_entities_in_range(EntityTables const& tables,
                                            PlayerSpatialData const& player,
                                            Vector3f const& origin,
                                            Team team,
                                            float radius,
                                            std::span<EntityId> out_entities) const
        -> std::uint32_t;
    auto collect_entities_of_type_in_range(EntityTables const& tables,
                                           PlayerSpatialData const& player,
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
        auto const bounds{entity_storage_.aabbs.const_view()};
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
                    auto const begin{entity_storage_.cell_offsets[cell]};
                    auto const end{begin + entity_storage_.cell_counts[cell]};
                    for (auto row{begin}; row < end; ++row) {
                        auto const index{static_cast<std::uint32_t>(row)};
                        auto const minimum{mins[index]};
                        auto const nearest{
                            component_min(component_max(origin, minimum), maxs[index])};
                        // Visit a spanning box only in the first cell shared with the query.
                        if (size_squared(origin - nearest) <= radius * radius &&
                            component_max(first, collision::to_cell_coord(spec, minimum)) ==
                                collision::CellCoord{x, y, z}) {
                            visit(entity_storage_.entities[index]);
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
        collision::WorldAABBs bounds,
        std::pmr::memory_resource& scratch = *std::pmr::get_default_resource());
    void refresh_spatial_index(EntityTables const& tables, PlayerSpatialData const& player);
    void detect_overlaps(EntityTables const& lookups,
                         std::span<EntityId const> overlap_candidates,
                         collision::EntityEntityOverlaps& entity_overlaps,
                         FrameArray<EntityId>& static_overlaps,
                         FrameMemoryResource* scratch_resource);
    // Debug snapshot of the last rebuild; may include entities removed later in Resolution.
    auto entity_collision_bounds() const -> collision::EntityCellData::CompactConstView;
    auto static_collision_bounds() const -> collision::WorldAABBs::CompactConstView;
  private:
    /* **************************************** */
    // Tracing
    /* **************************************** */
    enum class TraceKind : std::uint8_t {
        Line,
        Sweep,
    };

    enum class IgnoredEntityMode : std::uint8_t {
        None,
        PerTrace,
    };

    template <TraceKind Kind,
              IgnoredEntityMode IgnoredMode,
              collision::TraceEntityFilter EntityFilter>
    void trace_aabbs_impl(LineTraceBatch traces,
                          TraceHits::CompactView hits,
                          std::span<EntityId const> ignored_entities,
                          Vector3f moving_half_extent,
                          EntityTables const* tables,
                          EntityId player_id) const;

    template <typename IncludeEntity>
    auto collect_entities_in_range(EntityTables const& tables,
                                   PlayerSpatialData const& player,
                                   Vector3f origin,
                                   float radius,
                                   std::span<EntityId> out_entities,
                                   IncludeEntity&& include_entity) const -> std::uint32_t;
    auto cell_entities(collision::CellCoord cell_coord) const -> std::span<EntityId const>;

    /* **************************************** */
    // Entity grid and overlaps
    /* **************************************** */
    void begin_entity_grid();
    // Allocate output rows before binding the writer; keep storage fixed until writing finishes.
    void write_entity_bounds(collision::entity_cell_data::View const& output,
                             collision::EntityAabbRow output_row,
                             EntityId id,
                             WorldAABB bounds);
    void finish_entity_grid();

    auto gather_bounds(EntityTables const& tables,
                       EntityRuns const& batch,
                       std::span<EntityId> ids,
                       std::span<WorldAABB> bounds) const -> std::uint32_t;
    template <bool Write>
    auto overlaps_impl(WorldAABB const& query_bounds,
                       EntityId ignored_entity,
                       collision::OverlapEntryCount& entity_count,
                       std::span<EntityId> out_entities) const -> bool;
    void finalize_overlaps(collision::EntityEntityOverlaps& entity_overlaps,
                           FrameMemoryResource* scratch_resource);

    /* **************************************** */
    // State
    /* **************************************** */
    collision::ValidCollisionGridSpec const spec_;
    collision::CollisionGridEntityStorage entity_storage_;
    collision::CollisionGridStaticStorage static_storage_;
    collision::EntityAABBs entity_aabbs_;
    EntityTypeRadii entity_radii_{};
};
}
