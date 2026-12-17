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
#include <ioj/vector_value_math.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <string>
#include <vector>

namespace ioj::sim {
struct EntityTables;
struct EntityRuns;
}

namespace ioj::sim::collision {
struct CollisionGridEntities;

// Index world bounds for spatial queries.
struct CollisionUniformGrid {
    /* **************************************** */
    // Construction and lifecycle
    /* **************************************** */
    explicit CollisionUniformGrid(
        ValidCollisionGridSpec const spec,
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : spec_{spec}
        , entity_storage_{collision::num_cells(spec).value(), memory}
        , static_storage_{memory} {}
    CollisionUniformGrid(CollisionUniformGrid const&) = delete;
    CollisionUniformGrid(CollisionUniformGrid&&) = delete;
    auto operator=(CollisionUniformGrid const&) -> CollisionUniformGrid& = delete;
    auto operator=(CollisionUniformGrid&&) -> CollisionUniformGrid& = delete;

    /* **************************************** */
    // Grid spec
    /* **************************************** */
    auto grid_spec() const noexcept -> CollisionGridSpec { return spec_.get(); }
    auto max_grid_coord() const noexcept -> CellCoord;
    auto num_cells() const -> GridCellCount;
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
    auto gather_bounds(EntityTables const& tables,
                       EntityRuns const& batch,
                       std::span<EntityId> ids,
                       std::span<WorldAABB> bounds) const -> std::uint32_t;
    auto cell_entities(CellCoord const cell_coord) const -> std::span<EntityId const> {
        auto const dimensions{spec_.ref().dimensions};
        assert(cell_coord.x() >= 0 && cell_coord.x() < dimensions.x() && cell_coord.y() >= 0 &&
               cell_coord.y() < dimensions.y() && cell_coord.z() >= 0 &&
               cell_coord.z() < dimensions.z());

        auto const row_stride{dimensions.x()};
        auto const plane_stride{row_stride * dimensions.y()};
        auto const cell_index{cell_coord.x() + cell_coord.y() * row_stride +
                              cell_coord.z() * plane_stride};
        auto const element{static_cast<std::size_t>(cell_index)};
        auto const count{entity_storage_.cell_counts[element]};
        if (count == 0) {
            return {};
        }

        return std::span{entity_storage_.entities}.subspan(
            static_cast<std::size_t>(entity_storage_.cell_offsets[element]), count);
    }

    /* **************************************** */
    // Spatial queries
    /* **************************************** */
    void for_each_entity_intersecting_sphere(Vector3f origin, float radius, auto visit) const {
        Vector3f const extent{radius, radius, radius};
        auto const [lower, upper]{to_cell_coord_bounds(origin - extent, origin + extent)};
        auto const first{component_max(lower, CellCoord{})};
        auto const last{component_min(upper, max_grid_coord())};
        auto const bounds{entity_storage_.aabbs.const_view()};
        auto const mins{bounds.view_min_points().resolve()};
        auto const maxs{bounds.view_max_points().resolve()};
        auto const dimensions{spec_.ref().dimensions};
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
                            component_max(first, to_cell_coord(minimum)) == CellCoord{x, y, z}) {
                            visit(entity_storage_.entities[index]);
                        }
                    }
                }
            }
        }
    }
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
                     EntityTables const* tables = nullptr,
                     EntityId player_id = {}) const;
    void sweep_aabbs(LineTraceBatch const& centre_paths,
                     Vector3f moving_half_extent,
                     TraceHits::CompactView const& hits,
                     std::span<EntityId const> ignored_entities = {},
                     TraceEntityFilter entity_filter = TraceEntityFilter::None) const;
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
                          EntityTables const* tables,
                          EntityId player_id) const;

    /* **************************************** */
    // State
    /* **************************************** */
    ValidCollisionGridSpec const spec_;
    CollisionGridEntityStorage entity_storage_;
    CollisionGridStaticStorage static_storage_;
};
}
