#pragma once
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/collision/collision_system.h>
#include <ioj/sim/collision/line_traces.h>
#include <ioj/sim/collision/query_result_types.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_instance_handle.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/team_relationships.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

namespace ioj::sim {
class EntityLookupTables;
struct EntityTables;
class LevelReadAccess;
struct SpatialQueryManager;
struct SpatialQueryManagerTestAccess;
}

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
// Query published entity motion through the collision grid.
// Query after publishing lookup rows and refreshing the grid, during Thinking, Action,
// or pre-compaction Resolution.
// Supplied lookups must correspond to the current grid and borrowed motion views.
struct SpatialQueryManager {
  public:
    /* **************************************** */
    // Construction and setup
    /* **************************************** */
    explicit SpatialQueryManager(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : collision_system_{memory} {}
    SpatialQueryManager(SpatialQueryManager const&) = delete;
    SpatialQueryManager(SpatialQueryManager&&) = delete;
    auto operator=(SpatialQueryManager const&) -> SpatialQueryManager& = delete;
    auto operator=(SpatialQueryManager&&) -> SpatialQueryManager& = delete;

    void initialise(collision::CollisionGridSpec grid_spec,
                    collision::EntityAABBs const& entity_bounds);
    auto grid_spec() const noexcept -> collision::CollisionGridSpec {
        return collision_system_.uniform_grid_.spec();
    }
    auto collision_chunks() const noexcept -> collision::CollisionChunkView {
        return collision_system_.uniform_grid_.collision_chunks();
    }

    void set_relationships(TeamRelationships const& relationships) {
        relationships_ = relationships;
    }
    void set_grid_instrumentation(bool enabled) const {
        collision_system_.uniform_grid_.set_instrumentation(enabled);
    }
    auto grid_statistics() const -> collision::CollisionGridStatistics {
        return collision_system_.uniform_grid_.statistics();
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
                                      FrameMemoryResource* scratch_resource,
                                      std::span<EntityId const> ignored_entities = {}) const;
    void have_clear_lines(vectors3f::ConstView start_locations,
                          vectors3f::ConstView end_locations,
                          std::span<LineQueryResult> clear_lines,
                          FrameMemoryResource* scratch_resource,
                          std::span<EntityId const> ignored_entities = {}) const;
    void trace_closest_lines(vectors3f::ConstView start_locations,
                             vectors3f::ConstView end_locations,
                             TraceHits::CompactView out_hits,
                             std::span<EntityId const> ignored_entities = {}) const;
    void sweep_closest_aabbs(
        vectors3f::ConstView start_locations,
        vectors3f::ConstView end_locations,
        Vector3f moving_half_extent,
        TraceHits::CompactView out_hits,
        std::span<EntityId const> ignored_entities = {},
        collision::TraceEntityFilter entity_filter = collision::TraceEntityFilter::None,
        std::span<EntityId const> ignored_launchers = {}) const;

    /* **************************************** */
    // Scalar and entity queries
    /* **************************************** */
    static auto range_query_capacity(EntityLookupTables const& lookups) noexcept -> std::uint32_t;
    // Both spans need capacity for all published rows. Zero visited once and use a fresh
    // nonzero generation for each query against the same published grid.
    auto collect_hostile_entities_in_range(EntityLookupTables const& lookups,
                                           Vector3d origin,
                                           Team team,
                                           double radius,
                                           std::span<EntityId> out_entities,
                                           std::span<std::uint32_t> visited,
                                           std::uint32_t generation) const -> std::uint32_t;
    auto collect_non_team_entities_in_range(EntityLookupTables const& lookups,
                                            Vector3f const& origin,
                                            Team const team,
                                            float const radius,
                                            std::span<EntityId> const out_entities) const
        -> std::uint32_t;
    auto collect_entities_of_type_in_range(EntityLookupTables const& lookups,
                                           Vector3f const& origin,
                                           EntityType entity_type,
                                           float radius,
                                           EntityId ignored_entity,
                                           std::span<EntityId> out_entities) const -> std::uint32_t;
    void are_spheres_in_bounds(vectors3f::ConstView centres,
                               float radius,
                               std::span<collision::SphereInBoundsResult> out_results) const;
    auto local_entity_bounds() const noexcept -> collision::EntityAABBs const& {
        return collision_system_.entity_aabbs_;
    }
    auto entity_radius(EntityType type, std::uint32_t row) const noexcept -> float;
    auto entity_type_radius(EntityType entity_type) const noexcept -> float;
    auto entity_type_radii() const noexcept -> EntityTypeRadii const&;
    void copy_entity_locations(EntityLookupTables const& lookups,
                               std::span<EntityId const> ids,
                               vectors3f::View output,
                               FrameMemoryResource* scratch_resource) const;
    void copy_entity_motion(EntityLookupTables const& lookups,
                            std::span<EntityId const> ids,
                            vectors3f::View locations,
                            vectors3f::View velocities,
                            std::span<EntityInstanceHandle> handles,
                            FrameMemoryResource* scratch_resource) const;

    /* **************************************** */
    // Collision and spatial-index lifecycle
    /* **************************************** */
    void set_static_collision(
        collision::WorldAABBs bounds,
        std::pmr::memory_resource& scratch = *std::pmr::get_default_resource());
    void refresh_spatial_index(LevelReadAccess const& level);
    void detect_overlaps(EntityLookupTables const& lookups,
                         std::span<EntityId const> overlap_candidates,
                         collision::EntityEntityOverlaps& entity_overlaps,
                         collision::EntityStaticOverlaps& static_overlaps,
                         FrameMemoryResource* scratch_resource);
    // Debug snapshot of the last rebuild; may include entities removed later in Resolution.
    auto entity_collision_bounds() const -> collision::EntityCellData::CompactConstView;
    // Unique collision hull rows in cells touched by the box, in publication order.
    void collect_hull_candidates(WorldAABB bounds, std::pmr::vector<std::uint32_t>& rows) const;
    auto static_collision_bounds() const -> collision::WorldAABBs::CompactConstView;
  private:
    friend struct SpatialQueryManagerTestAccess;

    void bind_motion(EntityTables const& tables);

    /* **************************************** */
    // State
    /* **************************************** */
    collision::CollisionSystem collision_system_;
    TeamRelationships relationships_{};
    EntityTypeRadii entity_radii_{};
    double pivot_query_padding_{};
    EntityTables const* tables_{};
};
}
