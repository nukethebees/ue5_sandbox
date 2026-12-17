#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/collision_uniform_grid.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/entity_overlaps.h>
#include <ioj/sim/collision/line_traces.h>
#include <ioj/sim/entities/entity_id.h>

#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
struct EntityTables;
class LevelReadAccess;
struct SpatialQueryManager;
struct SpatialQueryManagerTestAccess;
}

namespace ioj::sim::collision {

class CollisionSystem {
  public:
    CollisionSystem(CollisionSystem const&) = delete;
    CollisionSystem(CollisionSystem&&) = delete;
    auto operator=(CollisionSystem const&) -> CollisionSystem& = delete;
    auto operator=(CollisionSystem&&) -> CollisionSystem& = delete;

  private:
    friend ::ioj::sim::SpatialQueryManager, ::ioj::sim::SpatialQueryManagerTestAccess;

    /* **************************************** */
    // Construction and setup
    /* **************************************** */
    CollisionSystem(ValidCollisionGridSpec const spec,
                    EntityAABBs const& bounds,
                    std::pmr::memory_resource& memory)
        : uniform_grid_{spec, memory}
        , entity_aabbs_{bounds} {}

    void set_static_collision(WorldAABBs bounds, std::pmr::memory_resource& scratch);

    /* **************************************** */
    // Spatial-index lifecycle
    /* **************************************** */
    void refresh_spatial_index(LevelReadAccess const& level);

    /* **************************************** */
    // Overlap detection
    /* **************************************** */
    void detect_overlaps(EntityTables const& lookups,
                         std::span<EntityId const> overlap_candidates,
                         EntityEntityOverlaps& entity_overlaps,
                         EntityStaticOverlaps& static_overlaps,
                         FrameMemoryResource* scratch_resource);
    void finalize_overlaps(EntityEntityOverlaps& entity_overlaps,
                           EntityStaticOverlaps& static_overlaps,
                           FrameMemoryResource* scratch_resource);

    /* **************************************** */
    // Bounds
    /* **************************************** */
    auto entity_collision_bounds() const -> EntityCellData::CompactConstView;
    auto static_collision_bounds() const -> WorldAABBs::CompactConstView;

    /* **************************************** */
    // State
    /* **************************************** */
    CollisionUniformGrid uniform_grid_;
    EntityAABBs entity_aabbs_;
};
}
