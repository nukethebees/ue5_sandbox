#pragma once
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/collision/collision_uniform_grid.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/entity_overlaps.h>
#include <ioj/sim/collision/line_traces.h>
#include <ioj/sim/collision/query_result_types.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/entity_type_radii.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

namespace ioj::sim {
struct EntityTables;
struct PlayerSpatialData;
class LevelReadAccess;
struct SpatialQueryManager;
struct SpatialQueryManagerTestAccess;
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

    auto grid_spec() const noexcept -> collision::CollisionGridSpec {
        return uniform_grid_.grid_spec();
    }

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
        uniform_grid_.for_each_entity_intersecting_sphere(origin, radius, visit);
    }
    auto entity_type_radius(EntityType entity_type) const noexcept -> float;
    auto entity_type_radii() const noexcept -> EntityTypeRadii const&;

    /* **************************************** */
    // Collision and spatial-index lifecycle
    /* **************************************** */
    void set_static_collision(
        collision::WorldAABBs bounds,
        std::pmr::memory_resource& scratch = *std::pmr::get_default_resource());
    void refresh_spatial_index(LevelReadAccess const& level);
    void detect_overlaps(EntityTables const& lookups,
                         std::span<EntityId const> overlap_candidates,
                         collision::EntityEntityOverlaps& entity_overlaps,
                         collision::EntityStaticOverlaps& static_overlaps,
                         FrameMemoryResource* scratch_resource);
    // Debug snapshot of the last rebuild; may include entities removed later in Resolution.
    auto entity_collision_bounds() const -> collision::EntityCellData::CompactConstView;
    auto static_collision_bounds() const -> collision::WorldAABBs::CompactConstView;
  private:
    friend SpatialQueryManagerTestAccess;

    void finalize_overlaps(collision::EntityEntityOverlaps& entity_overlaps,
                           collision::EntityStaticOverlaps& static_overlaps,
                           FrameMemoryResource* scratch_resource);

    /* **************************************** */
    // State
    /* **************************************** */
    collision::CollisionUniformGrid uniform_grid_;
    collision::EntityAABBs entity_aabbs_;
    EntityTypeRadii entity_radii_{};
};
}
