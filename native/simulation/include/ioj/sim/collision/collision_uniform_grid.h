#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/collision/collision_grid_entity_storage.h>
#include <ioj/sim/collision/collision_grid_static_storage.h>
#include <ioj/sim/collision/collision_types.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/collision/trace_entity_filter.h>
#include <ioj/sim/collision/trace_hits.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>

namespace ioj::sim {
class EntityLookupTables;
}

namespace ioj::sim::collision {
struct CollisionGridEntities;

// Index world bounds for spatial queries.
struct CollisionUniformGrid {
    /* **************************************** */
    // Construction and lifecycle
    /* **************************************** */
    explicit CollisionUniformGrid(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : entity_storage_{memory}
        , static_storage_{memory} {}
    CollisionUniformGrid(CollisionUniformGrid const&) = delete;
    CollisionUniformGrid(CollisionUniformGrid&&) = delete;
    auto operator=(CollisionUniformGrid const&) -> CollisionUniformGrid& = delete;
    auto operator=(CollisionUniformGrid&&) -> CollisionUniformGrid& = delete;
    void reset();

    /* **************************************** */
    // Grid spec
    /* **************************************** */
    auto is_configured() const noexcept -> bool;
    // Rebuild entity and static grids after changing the spec, before querying them.
    void set_spec(CollisionGridSpec spec) noexcept;
    auto grid_dims() const noexcept -> CellCoord;
    auto max_grid_coord() const noexcept -> CellCoord;
    auto cell_dims() const noexcept -> Vector3f;
    auto num_cells() const -> std::uint64_t;
    auto spec() const noexcept -> CollisionGridSpec { return spec_; }
    auto collision_chunks() const noexcept -> CollisionChunkView {
        return {spec_,
                entity_storage_.directory.active_indices(),
                static_storage_.directory().active_indices()};
    }
    auto statistics() const -> CollisionGridStatistics;
    void set_instrumentation(bool enabled) const {
        instrumentation_.store(enabled, std::memory_order_relaxed);
    }
    auto measure_range() const -> GridActivity::Measurement {
        return {instrumentation_.load(std::memory_order_relaxed) ? &range_activity_ : nullptr, 1};
    }
    auto has_dynamic_chunk(CellCoord cell) const -> bool {
        return entity_storage_.directory.has_chunk(cell);
    }
    auto to_cell_coord(Vector3f pos) const -> CellCoord;
    auto to_cell_coord_bounds(Vector3f min_point, Vector3f max_point) const -> CellCoordBounds;
    auto is_cell_coord_in_bounds(CellCoord coord) const -> bool;
    auto is_cell_coord_in_bounds(CellCoord min_coord, CellCoord max_coord) const -> bool;
    void are_spheres_in_bounds(vectors3f::ConstView centres,
                               float radius,
                               std::span<SphereInBoundsResult> out_results) const;
    static auto to_string(CellCoord value) -> std::string;

    /* **************************************** */
    // Static collision
    /* **************************************** */
    void set_static_aabbs(WorldAABBs static_aabbs,
                          std::pmr::memory_resource& scratch = *std::pmr::get_default_resource());
    auto static_aabbs() const noexcept -> WorldAABBs const& { return static_storage_.aabbs(); }

    /* **************************************** */
    // Entity collision
    /* **************************************** */
    void rebuild_entity_grid(EntityAABBs const& entity_aabbs,
                             CollisionGridEntities const& entities);
    auto entity_world_bounds() const -> EntityCellData::CompactConstView;
    auto entity_aabb_row(EntityId const id) const noexcept -> EntityAabbRow {
        if (!id.is_valid()) {
            return invalid_entity_aabb_row;
        }
        auto const& rows{entity_storage_.bounds_rows_by_id[id.entity_type()]};
        auto const index{id.index()};
        return index < rows.size() ? rows[index] : invalid_entity_aabb_row;
    }
    auto cell_entities(CellCoord const cell_coord) const -> std::span<EntityId const> {
        assert(is_cell_coord_in_bounds(cell_coord));

        auto const* range{entity_storage_.directory.range(cell_coord)};
        return range ? std::span{entity_storage_.entities}.subspan(range->offset, range->count)
                     : std::span<EntityId const>{};
    }

    /* **************************************** */
    // Spatial queries
    /* **************************************** */
    struct OverlapCounts {
        OverlapEntryCount entities{};
        OverlapEntryCount static_geometry{};
    };

    // Count multi-cell duplicates so the caller can allocate exact output spans before writing.
    auto count_overlaps(WorldAABB const& query_bounds, EntityId ignored_entity) const
        -> OverlapCounts;
    // Keep the grid and entity state unchanged between counting and writing.
    void write_overlaps(WorldAABB const& query_bounds,
                        EntityId ignored_entity,
                        std::span<EntityId> out_entities,
                        std::span<StaticGeometryIndex> out_static_geometry_indices) const;
    void trace_aabbs(LineTraceBatch const& traces,
                     TraceHits::CompactView const& hits,
                     std::span<EntityId const> ignored_entities = {},
                     EntityLookupTables const* live_lookups = nullptr) const;
    void sweep_aabbs(LineTraceBatch const& centre_paths,
                     Vector3f moving_half_extent,
                     TraceHits::CompactView const& hits,
                     std::span<EntityId const> ignored_entities = {},
                     TraceEntityFilter entity_filter = TraceEntityFilter::None,
                     std::span<EntityId const> ignored_launchers = {},
                     EntityLookupTables const* live_lookups = nullptr) const;
  private:
    void begin_entity_grid();
    // Allocate output rows before binding the writer; keep storage fixed until writing finishes.
    void write_entity_bounds(entity_cell_data::View const& output,
                             EntityAabbRow output_row,
                             EntityId id,
                             WorldAABB bounds);
    void finish_entity_grid();

    /* **************************************** */
    // Static-grid building
    /* **************************************** */
    void rebuild_static_grid(std::pmr::memory_resource& scratch);

    /* **************************************** */
    // Tracing
    /* **************************************** */
    template <bool Write>
    auto overlaps_impl(WorldAABB const& query_bounds,
                       EntityId ignored_entity,
                       std::span<EntityId> out_entities,
                       std::span<StaticGeometryIndex> out_static_geometry_indices) const
        -> OverlapCounts;

    enum class TraceKind : std::uint8_t {
        Line,
        Sweep,
    };

    enum class IgnoredEntityMode : std::uint8_t {
        None,
        PerTrace,
    };

    template <TraceKind Kind, IgnoredEntityMode IgnoredMode, TraceEntityFilter EntityFilter>
    void trace_aabbs_impl(LineTraceBatch traces,
                          TraceHits::CompactView hits,
                          std::span<EntityId const> ignored_entities,
                          Vector3f moving_half_extent,
                          std::span<EntityId const> ignored_launchers,
                          EntityLookupTables const* live_lookups) const;

    /* **************************************** */
    // State
    /* **************************************** */
    CollisionGridSpec spec_{};
    mutable std::atomic<bool> instrumentation_{};
    mutable GridActivity line_activity_;
    mutable GridActivity sweep_activity_;
    mutable GridActivity range_activity_;
    mutable GridActivity overlap_activity_;
    GridActivity rebuild_activity_;
    GridActivity static_activity_;
    CollisionGridEntityStorage entity_storage_;
    CollisionGridStaticStorage static_storage_;
};
}
