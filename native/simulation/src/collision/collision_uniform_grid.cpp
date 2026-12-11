#include "ioj/sim/collision/collision_uniform_grid.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/collision/grid_traversal.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <memory_resource>
#include <utility>

namespace ioj::sim::collision {
/* **************************************** */
// Construction and lifecycle
/* **************************************** */
void CollisionUniformGrid::reset() {
    spec_ = {};

    auto& storage{entity_storage_};
    storage.directory.clear();
    storage.entities.clear();
    storage.aabbs.reset();
    storage.rebuild_entity_data.reset();
    for (auto& rows : storage.bounds_rows_by_id) {
        rows.clear();
    }

    static_storage_.reset();
}

/* **************************************** */
// Grid spec
/* **************************************** */
auto CollisionUniformGrid::is_configured() const noexcept -> bool {
    return collision::is_configured(spec_);
}
void CollisionUniformGrid::set_spec(CollisionGridSpec const spec) noexcept {
    spec_ = spec;
}
auto CollisionUniformGrid::grid_dims() const noexcept -> collision::CellCoord {
    return spec_.dimensions;
}
auto CollisionUniformGrid::max_grid_coord() const noexcept -> collision::CellCoord {
    return spec_.dimensions - 1;
}
auto CollisionUniformGrid::cell_dims() const noexcept -> Vector3f {
    return spec_.cell_dimensions;
}
auto CollisionUniformGrid::num_cells() const -> std::uint64_t {
    return collision::num_cells(spec_);
}
auto CollisionUniformGrid::statistics() const -> CollisionGridStatistics {
    CollisionGridStatistics result{};
    auto const& dynamic{entity_storage_.directory};
    auto const& fixed{static_storage_.directory()};
    result.chunk_side = spec_.chunk_side;
    result.logical_cells = num_cells();
    result.directory_entries = std::max(dynamic.directory_entries(), fixed.directory_entries());
    result.dynamic_active_chunks = dynamic.active_chunks();
    result.static_active_chunks = fixed.active_chunks();
    result.dynamic_allocated_chunks = dynamic.allocated_chunks();
    result.static_allocated_chunks = fixed.allocated_chunks();
    result.dynamic_occupied_cells = dynamic.occupied_cells();
    result.static_occupied_cells = fixed.occupied_cells();
    result.dynamic_memberships = entity_storage_.entities.size();
    result.static_memberships = static_storage_.memberships();
    result.dynamic_directory_bytes = dynamic.directory_bytes();
    result.static_directory_bytes = fixed.directory_bytes();
    result.directory_bytes = result.dynamic_directory_bytes + result.static_directory_bytes;
    result.dynamic_chunk_bytes = dynamic.chunk_bytes();
    result.static_chunk_bytes = fixed.chunk_bytes();
    result.chunk_bytes = result.dynamic_chunk_bytes + result.static_chunk_bytes;
    result.dynamic_membership_bytes = entity_storage_.entities.capacity() * sizeof(EntityId) +
                                      entity_storage_.aabbs.allocated_bytes() +
                                      entity_storage_.rebuild_entity_data.allocated_bytes();
    for (auto const& rows : entity_storage_.bounds_rows_by_id) {
        result.dynamic_membership_bytes += rows.capacity() * sizeof(EntityAabbRow);
    }
    result.static_membership_bytes = static_storage_.membership_bytes();
    result.membership_bytes = result.dynamic_membership_bytes + result.static_membership_bytes;
    result.rebuild_count = rebuild_activity_.count.load(std::memory_order_relaxed);
    result.rebuild_nanoseconds = rebuild_activity_.nanoseconds.load(std::memory_order_relaxed);
    result.static_build_count = static_activity_.count.load(std::memory_order_relaxed);
    result.static_build_nanoseconds = static_activity_.nanoseconds.load(std::memory_order_relaxed);
    result.line_queries = line_activity_.count.load(std::memory_order_relaxed);
    result.line_nanoseconds = line_activity_.nanoseconds.load(std::memory_order_relaxed);
    result.range_queries = range_activity_.count.load(std::memory_order_relaxed);
    result.range_nanoseconds = range_activity_.nanoseconds.load(std::memory_order_relaxed);
    result.sweep_queries = sweep_activity_.count.load(std::memory_order_relaxed);
    result.sweep_nanoseconds = sweep_activity_.nanoseconds.load(std::memory_order_relaxed);
    result.overlap_queries = overlap_activity_.count.load(std::memory_order_relaxed);
    result.overlap_nanoseconds = overlap_activity_.nanoseconds.load(std::memory_order_relaxed);
    return result;
}
auto CollisionUniformGrid::to_cell_coord(Vector3f const pos) const -> collision::CellCoord {
    return collision::to_cell_coord(spec_, pos);
}
auto CollisionUniformGrid::to_cell_coord_bounds(Vector3f const min_point,
                                                Vector3f const max_point) const -> CellCoordBounds {
    auto const bounds{collision::to_cell_coord_bounds(spec_, min_point, max_point)};
    return {bounds.min, bounds.max};
}
auto CollisionUniformGrid::is_cell_coord_in_bounds(collision::CellCoord const coord) const -> bool {
    return collision::is_cell_coord_in_bounds(spec_, coord);
}
auto CollisionUniformGrid::is_cell_coord_in_bounds(collision::CellCoord const min_coord,
                                                   collision::CellCoord const max_coord) const
    -> bool {
    return is_cell_coord_in_bounds(min_coord) && is_cell_coord_in_bounds(max_coord);
}
void CollisionUniformGrid::are_spheres_in_bounds(
    vectors3f::ConstView const centres,
    float const radius,
    std::span<SphereInBoundsResult> const out_results) const {
    collision::are_spheres_in_bounds(spec_, centres, radius, out_results);
}
auto CollisionUniformGrid::to_string(collision::CellCoord const value) -> std::string {
    return std::format("({}, {}, {})", value.x(), value.y(), value.z());
}

/* **************************************** */
// Static collision
/* **************************************** */
void CollisionUniformGrid::set_static_aabbs(WorldAABBs static_aabbs,
                                            std::pmr::memory_resource& scratch) {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::set_static_aabbs");

    if (!is_configured()) {
        fatal_error("Cannot build static geometry for an unconfigured grid");
    }

    static_storage_.set_aabbs(std::move(static_aabbs));
    rebuild_static_grid(scratch);
}
void CollisionUniformGrid::rebuild_static_grid(std::pmr::memory_resource& scratch) {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::rebuild_static_grid");

    GridActivity::Measurement elapsed{&static_activity_, 1};
    auto const result{static_storage_.rebuild(spec_, scratch)};
    if (!result) {
        auto const error{result.error()};
        fatal_error(
            std::format("Static collision grid build failed: code={}, AABB={}, cell={}, count={}",
                        std::to_underlying(error.code),
                        error.aabb_index.value(),
                        to_string(error.cell),
                        error.count));
    }
}

/* **************************************** */
// Entity collision
/* **************************************** */
void CollisionUniformGrid::rebuild_entity_grid(EntityAABBs const& entity_aabbs,
                                               CollisionGridEntities const& entities) {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::rebuild_entity_grid");
    GridActivity::Measurement elapsed{&rebuild_activity_, 1};
    begin_entity_grid();
    assert(entities.power_nodes.size() == entities.ids[EntityType::PowerNode].size());
    assert(entities.resource_buildings.size() == entities.ids[EntityType::ResourceBuilding].size());
    auto& storage{entity_storage_};
    std::uint64_t total{};
    for (auto const ids : entities.ids) {
        total += ids.size();
    }
    if (total > EntityCellData::max_capacity) {
        fatal_error("Collision-grid entity bounds exceed storage capacity");
    }
    storage.rebuild_entity_data.add_uninitialised(static_cast<std::uint32_t>(total));
    auto const output{storage.rebuild_entity_data.view().resolve()};
    EntityAabbRow output_row{};
    for (auto const type : {EntityType::PlayerShip,
                            EntityType::CapitalShip,
                            EntityType::Turret,
                            EntityType::Fighter,
                            EntityType::RepairCraft,
                            EntityType::Mine,
                            EntityType::Asteroid,
                            EntityType::ResourceDeposit,
                            EntityType::PowerNode,
                            EntityType::PointsFactory,
                            EntityType::ResourceBuilding,
                            EntityType::Transport,
                            EntityType::MissilePlatform,
                            EntityType::Missile}) {
        auto const ids{entities.ids[type]};
        if (ids.empty()) {
            continue;
        }
        auto const healths{is_damageable(type) ? entities.health.const_view(type)
                                               : HealthConstView{}};
        auto const locations{entities.locations.const_view(type)};
        auto& rows{storage.bounds_rows_by_id[type]};
        rows.resize(locations.rows.size(), invalid_entity_aabb_row);
        auto const rotations{entities.orientations.const_view(type)};
        auto const count{ids.size()};
        for (std::size_t row{}; row < count; ++row) {
            auto const id{ids[row]};
            if (!healths.is_empty() && is_dead(healths.health(id))) {
                continue;
            }
            rows[id.index()] = output_row;
            auto const mode{type == EntityType::PowerNode
                                ? entities.power_nodes[row].power_node_mode
                                : PowerNodeMode::Generator};
            auto const building{type == EntityType::ResourceBuilding
                                    ? entities.resource_buildings[row].resource_building_mode
                                    : ResourceBuildingMode::Consumer};
            auto const bounds{make_entity_world_bounds(
                entity_aabbs, type, locations[id], rotations[id], mode, building)};
            write_entity_bounds(output, output_row++, id, bounds);
        }
    }

    storage.rebuild_entity_data.set_num(output_row);
    finish_entity_grid();
}
void CollisionUniformGrid::begin_entity_grid() {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::begin_entity_grid");
    if (!is_configured()) {
        fatal_error("Cannot rebuild an unconfigured collision grid");
    }

    auto& storage{entity_storage_};
    storage.directory.configure(spec_);
    for (auto const id : storage.rebuild_entity_data.const_view().entity_ids()) {
        storage.bounds_rows_by_id[id.entity_type()][id.index()] = invalid_entity_aabb_row;
    }
    storage.rebuild_entity_data.reset();
}
void CollisionUniformGrid::write_entity_bounds(entity_cell_data::View const& output,
                                               EntityAabbRow const output_row,
                                               EntityId const id,
                                               WorldAABB const bounds) {
    auto const& spec{spec_};
    auto& storage{entity_storage_};
    auto const entity_type{id.entity_type()};
    auto const [min_coord,
                max_coord]{collision::to_cell_coord_bounds(spec, bounds.min, bounds.max)};
    if (!is_cell_coord_in_bounds(min_coord, max_coord)) {
        fatal_error(
            std::format("Collision-grid entity ID {} type {} has world AABB ({}, {}, {}) through "
                        "({}, {}, {}), cell AABB {} through {}, outside grid dimensions {}",
                        id.raw_value(),
                        ioj::to_string(entity_type),
                        bounds.min.x(),
                        bounds.min.y(),
                        bounds.min.z(),
                        bounds.max.x(),
                        bounds.max.y(),
                        bounds.max.z(),
                        to_string(min_coord),
                        to_string(max_coord),
                        to_string(spec.dimensions)));
    }

    output.set(output_row, bounds.min, bounds.max, min_coord, max_coord, id);

    if (!storage.directory.accept_members(covered_cell_count(min_coord, max_coord),
                                          WorldAABBs::max_capacity)) {
        fatal_error(std::format(
            "Collision-grid membership capacity exceeded by {} {} with cell bounds {} through {}",
            ioj::to_string(entity_type),
            id.raw_value(),
            to_string(min_coord),
            to_string(max_coord)));
    }
    visit_cells(
        min_coord, max_coord, [&](CellCoord cell) { storage.directory.count_member(cell); });
}
void CollisionUniformGrid::finish_entity_grid() {
    auto& storage{entity_storage_};
    {
        SANDBOX_PROFILE_SCOPE("calculate entity cell offsets");
        auto const entry_count{storage.directory.index_members(WorldAABBs::max_capacity)};
        storage.aabbs.reset();
        storage.aabbs.add_uninitialised(entry_count);
        storage.entities.resize(static_cast<std::size_t>(entry_count));
    }

    {
        SANDBOX_PROFILE_SCOPE("scatter entities");

        auto const rebuild_entity_data{storage.rebuild_entity_data.const_view()};
        auto const entity_count{rebuild_entity_data.num()};

        auto const output{storage.aabbs.view()};
        auto const min_points{rebuild_entity_data.view_min_points().resolve()};
        auto const max_points{rebuild_entity_data.view_max_points().resolve()};
        auto const min_cells{rebuild_entity_data.view_min_cells().resolve()};
        auto const max_cells{rebuild_entity_data.view_max_cells().resolve()};
        auto const output_min_points{output.view_min_points().resolve()};
        auto const output_max_points{output.view_max_points().resolve()};
        auto const entity_ids{rebuild_entity_data.entity_ids()};

        for (std::uint32_t entity_index{}; entity_index < entity_count; ++entity_index) {
            auto const min_cell{min_cells[entity_index]};
            auto const max_cell{max_cells[entity_index]};
            auto const min_point{min_points[entity_index]};
            auto const max_point{max_points[entity_index]};

            visit_cells(min_cell, max_cell, [&](CellCoord cell) {
                auto const destination{storage.directory.next_destination(cell)};
                storage.entities[destination] = entity_ids[entity_index];
                output_min_points.set(destination, min_point);
                output_max_points.set(destination, max_point);
            });
        }
    }
}
auto CollisionUniformGrid::entity_world_bounds() const -> EntityCellData::CompactConstView {
    return entity_storage_.rebuild_entity_data.const_view();
}

/* **************************************** */
// Spatial queries
/* **************************************** */
auto CollisionUniformGrid::count_overlaps(WorldAABB const& query_bounds,
                                          EntityId const ignored_entity) const -> OverlapCounts {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::count_overlaps");
    return overlaps_impl<false>(query_bounds, ignored_entity, {}, {});
}
void CollisionUniformGrid::write_overlaps(
    WorldAABB const& query_bounds,
    EntityId const ignored_entity,
    std::span<EntityId> const out_entities,
    std::span<StaticGeometryIndex> const out_static_geometry_indices) const {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::write_overlaps");
    [[maybe_unused]] auto const counts{overlaps_impl<true>(
        query_bounds, ignored_entity, out_entities, out_static_geometry_indices)};
    assert(counts.entities == out_entities.size());
    assert(counts.static_geometry == out_static_geometry_indices.size());
}
template <bool Write>
auto CollisionUniformGrid::overlaps_impl(
    WorldAABB const& query_bounds,
    EntityId const ignored_entity,
    std::span<EntityId> const out_entities,
    std::span<StaticGeometryIndex> const out_static_geometry_indices) const -> OverlapCounts {
    OverlapCounts result{};
    auto const [min_coord, max_coord]{to_cell_coord_bounds(query_bounds.min, query_bounds.max)};
    assert(is_cell_coord_in_bounds(min_coord, max_coord));

    auto const overlaps_query{
        [&query_bounds](Vector3f const candidate_min, Vector3f const candidate_max) {
            return query_bounds.min.x() <= candidate_max.x() &&
                   query_bounds.max.x() >= candidate_min.x() &&
                   query_bounds.min.y() <= candidate_max.y() &&
                   query_bounds.max.y() >= candidate_min.y() &&
                   query_bounds.min.z() <= candidate_max.z() &&
                   query_bounds.max.z() >= candidate_min.z();
        }};
    auto const static_aabbs{static_storage_.aabbs().const_view()};
    auto const entity_aabbs{entity_storage_.aabbs.const_view()};
    auto const static_min_points{static_aabbs.view_min_points().resolve()};
    auto const static_max_points{static_aabbs.view_max_points().resolve()};
    auto const entity_min_points{entity_aabbs.view_min_points().resolve()};
    auto const entity_max_points{entity_aabbs.view_max_points().resolve()};

    GridActivity::Measurement elapsed{
        instrumentation_.load(std::memory_order_relaxed) ? &overlap_activity_ : nullptr, 1};
    visit_populated_cells<2, 0>(
        min_coord,
        max_coord,
        spec_.chunk_side,
        [&](CellCoord chunk) {
            return entity_storage_.directory.has_chunk(chunk) ||
                   static_storage_.directory().has_chunk(chunk);
        },
        [&](CellCoord cell) {
            if (auto const* range{entity_storage_.directory.range(cell)}) {
                auto const entities{
                    std::span{entity_storage_.entities}.subspan(range->offset, range->count)};
                auto const aabb_offset{range->offset};
                auto const entity_count{range->count};
                for (std::uint32_t entity_index{}; entity_index < entity_count; ++entity_index) {
                    auto const entity{entities[static_cast<std::size_t>(entity_index)]};
                    auto const id{entity};
                    if (id == ignored_entity) {
                        continue;
                    }

                    auto const aabb_index{aabb_offset + entity_index};
                    if (overlaps_query(entity_min_points[aabb_index],
                                       entity_max_points[aabb_index])) {
                        if constexpr (Write) {
                            assert(result.entities < out_entities.size());
                            out_entities[result.entities] = id;
                        }
                        ++result.entities;
                    }
                }
            }

        // per-cell geometry.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
            auto const static_indices{static_storage_.aabb_indices_for_cell(cell)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            for (auto const static_index : static_indices) {
                auto const static_aabb_index{
                    static_cast<StaticGeometryIndex::value_type>(static_index)};
                if (overlaps_query(static_min_points[static_aabb_index],
                                   static_max_points[static_aabb_index])) {
                    if constexpr (Write) {
                        assert(result.static_geometry < out_static_geometry_indices.size());
                        out_static_geometry_indices[result.static_geometry] =
                            StaticGeometryIndex{static_aabb_index};
                    }
                    ++result.static_geometry;
                }
            }
            return true;
        });
    return result;
}
void CollisionUniformGrid::trace_aabbs(LineTraceBatch const& traces,
                                       TraceHits::CompactView const& hits,
                                       std::span<EntityId const> const ignored_entities,
                                       EntityLookupTables const* const live_lookups) const {
    if (ignored_entities.empty()) {
        trace_aabbs_impl<TraceKind::Line, IgnoredEntityMode::None, TraceEntityFilter::None>(
            traces, hits, {}, {}, {}, live_lookups);
    } else {
        trace_aabbs_impl<TraceKind::Line, IgnoredEntityMode::PerTrace, TraceEntityFilter::None>(
            traces, hits, ignored_entities, {}, {}, live_lookups);
    }
}
void CollisionUniformGrid::sweep_aabbs(LineTraceBatch const& centre_paths,
                                       Vector3f const moving_half_extent,
                                       TraceHits::CompactView const& hits,
                                       std::span<EntityId const> const ignored_entities,
                                       TraceEntityFilter const entity_filter,
                                       std::span<EntityId const> const ignored_launchers,
                                       EntityLookupTables const* const live_lookups) const {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::sweep_aabbs");

    assert(is_nonnegative_finite(moving_half_extent));
    assert(ignored_launchers.empty() || ignored_launchers.size() == ignored_entities.size());

    auto const dispatch_filter{[&]<IgnoredEntityMode IgnoredMode>() {
        switch (entity_filter) {
            case TraceEntityFilter::None:
                trace_aabbs_impl<TraceKind::Sweep, IgnoredMode, TraceEntityFilter::None>(
                    centre_paths,
                    hits,
                    ignored_entities,
                    moving_half_extent,
                    ignored_launchers,
                    live_lookups);
                return;
            case TraceEntityFilter::ExcludeFighters:
                trace_aabbs_impl<TraceKind::Sweep, IgnoredMode, TraceEntityFilter::ExcludeFighters>(
                    centre_paths,
                    hits,
                    ignored_entities,
                    moving_half_extent,
                    ignored_launchers,
                    live_lookups);
                return;
        }
    }};

    if (ignored_entities.empty()) {
        dispatch_filter.template operator()<IgnoredEntityMode::None>();
    } else {
        dispatch_filter.template operator()<IgnoredEntityMode::PerTrace>();
    }
}

/* **************************************** */
// Tracing
/* **************************************** */
template <CollisionUniformGrid::TraceKind Kind,
          CollisionUniformGrid::IgnoredEntityMode IgnoredMode,
          TraceEntityFilter EntityFilter>
void CollisionUniformGrid::trace_aabbs_impl(LineTraceBatch const traces,
                                            TraceHits::CompactView const hits,
                                            std::span<EntityId const> const ignored_entities,
                                            Vector3f const moving_half_extent,
                                            std::span<EntityId const> const ignored_launchers,
                                            EntityLookupTables const* const live_lookups) const {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::trace_aabbs_impl");

    traces.validate();
    hits.validate();
    assert(traces.num() == hits.num());
    if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
        assert(ignored_entities.size() == static_cast<std::size_t>(traces.num()));
    }

    if (traces.num() == 0) {
        return;
    }

    auto const spec{spec_};
    auto const max_cell_coord{max_grid_coord()};
    auto const static_aabbs{static_storage_.aabbs().const_view()};
    auto const entity_aabbs{entity_storage_.aabbs.const_view()};
    auto const static_min_points{static_aabbs.view_min_points().resolve()};
    auto const static_max_points{static_aabbs.view_max_points().resolve()};
    auto const entity_min_points{entity_aabbs.view_min_points().resolve()};
    auto const entity_max_points{entity_aabbs.view_max_points().resolve()};

    CellCoord cell_padding{};
    if constexpr (Kind == TraceKind::Sweep) {
        for (std::size_t axis{}; axis < 3; ++axis) {
            auto const cells{std::ceil(static_cast<double>(moving_half_extent[axis]) /
                                       spec.cell_dimensions[axis])};
            cell_padding[axis] =
                static_cast<int>(std::min(cells, static_cast<double>(max_cell_coord[axis])));
        }
    }

    auto const hit_locations{hits.view_locations().resolve()};
    auto const hit_flags{hits.hits()};
    auto const hit_entities{hits.entities()};
    auto const hit_static_indices{hits.static_geometry_indices()};
    auto const half_size{grid_half_size(spec)};
    auto const trace_count{traces.num()};
    auto& activity{Kind == TraceKind::Line ? line_activity_ : sweep_activity_};
    GridActivity::Measurement elapsed{
        instrumentation_.load(std::memory_order_relaxed) ? &activity : nullptr, trace_count};
    for (std::uint32_t trace_index{}; trace_index < trace_count; ++trace_index) {
        auto const output_index{static_cast<std::size_t>(trace_index)};
        hit_flags[output_index] = TraceHit{};
        hit_entities[output_index] = EntityId{};
        hit_static_indices[output_index] = invalid_static_geometry_index;

        auto const start{traces.starts[trace_index]};
        auto const end{traces.ends[trace_index]};
        auto const delta{end - start};
        GridTraversal traversal;
        if (!GridTraversal::create(spec, start, end, traversal)) {
            continue;
        }

        auto current_cell{traversal.current_cell()};
        Vector3f inverse_delta{};
        for (std::int32_t axis{}; axis < 3; ++axis) {
            if (delta[axis] != 0.0f) {
                inverse_delta[axis] = 1.0f / delta[axis];
            }
        }

        auto const query_aabb{[&](Vector3f const minimum, Vector3f const maximum) {
            if constexpr (Kind == TraceKind::Sweep) {
                return sweep_aabb(
                    start, inverse_delta, delta, minimum, maximum, moving_half_extent);
            } else {
                return trace_aabb(start, inverse_delta, delta, minimum, maximum);
            }
        }};

        auto nearest_t{no_trace_hit};
        EntityId nearest_entity;
        StaticGeometryIndex nearest_static_index{invalid_static_geometry_index};
        EntityId ignored_entity{};
        EntityId ignored_launcher{};
        if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
            ignored_entity = ignored_entities[output_index];
            if (!ignored_launchers.empty()) {
                ignored_launcher = ignored_launchers[output_index];
            }
        }

        auto const trace_cell{[&](CellCoord const cell) {
            if (auto const* range{entity_storage_.directory.range(cell)}) {
                auto const entities{
                    std::span{entity_storage_.entities}.subspan(range->offset, range->count)};
                auto const aabb_offset{range->offset};
                auto const entity_count{range->count};
                for (std::uint32_t entity_index{}; entity_index < entity_count; ++entity_index) {
                    auto const entity{entities[static_cast<std::size_t>(entity_index)]};
                    auto const id{entity};
                    if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
                        if (id == ignored_entity || id == ignored_launcher) {
                            continue;
                        }
                    }
                    if constexpr (EntityFilter == TraceEntityFilter::ExcludeFighters) {
                        if (id.entity_type() == EntityType::Fighter) {
                            continue;
                        }
                    }

                    auto const aabb_index{aabb_offset + entity_index};
                    auto const hit_t{
                        query_aabb(entity_min_points[aabb_index], entity_max_points[aabb_index])};
                    if (hit_t < nearest_t ||
                        (std::isfinite(hit_t) && hit_t == nearest_t && id < nearest_entity)) {
                        if (live_lookups && !live_lookups->has_live_handle(id)) {
                            continue;
                        }

                        nearest_t = hit_t;
                        nearest_entity = id;
                        nearest_static_index = invalid_static_geometry_index;
                    }
                }
            }

            auto const static_indices{static_storage_.aabb_indices_for_cell(cell)};
            for (auto const static_index : static_indices) {
                auto const static_aabb_index{
                    static_cast<StaticGeometryIndex::value_type>(static_index)};
                auto const hit_t{query_aabb(static_min_points[static_aabb_index],
                                            static_max_points[static_aabb_index])};
                if (hit_t < nearest_t ||
                    (std::isfinite(hit_t) && hit_t == nearest_t && !nearest_entity.is_valid() &&
                     static_aabb_index < nearest_static_index.value())) {
                    nearest_t = hit_t;
                    nearest_entity = EntityId{};
                    nearest_static_index = StaticGeometryIndex{static_aabb_index};
                }
            }
        }};

        auto const side{static_cast<int>(spec.chunk_side)};
        auto const mask{side - 1};
        CellCoord last_chunk{-1, -1, -1};
        bool chunk_empty{};
        auto const try_advance_traversal{[&] {
            CellCoord const chunk_min{
                current_cell.x() & ~mask, current_cell.y() & ~mask, current_cell.z() & ~mask};
            if (last_chunk != chunk_min) {
                last_chunk = chunk_min;
                if constexpr (Kind == TraceKind::Line) {
                    chunk_empty = !entity_storage_.directory.has_chunk(chunk_min) &&
                                  !static_storage_.directory().has_chunk(chunk_min);
                } else {
                    CellCoord first{};
                    CellCoord last{};
                    for (std::size_t axis{}; axis < 3; ++axis) {
                        first[axis] = std::max(0, chunk_min[axis] - cell_padding[axis]) / side;
                        last[axis] = static_cast<int>(std::min<std::int64_t>(
                                         max_cell_coord[axis],
                                         static_cast<std::int64_t>(chunk_min[axis]) + mask +
                                             cell_padding[axis])) /
                                     side;
                    }
                    chunk_empty = true;
                    for (auto z{first.z()}; chunk_empty && z <= last.z(); ++z) {
                        for (auto y{first.y()}; chunk_empty && y <= last.y(); ++y) {
                            for (auto x{first.x()}; x <= last.x(); ++x) {
                                CellCoord const neighbour{x * side, y * side, z * side};
                                if (entity_storage_.directory.has_chunk(neighbour) ||
                                    static_storage_.directory().has_chunk(neighbour)) {
                                    chunk_empty = false;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            if (!(chunk_empty ? traversal.skip_chunk(spec.chunk_side) : traversal.advance())) {
                return false;
            }
            current_cell = traversal.current_cell();
            return true;
        }};

        if constexpr (Kind == TraceKind::Sweep) {
            auto const trace_z_range{[&](std::int32_t const x,
                                         std::int32_t const y,
                                         std::int32_t const min_z,
                                         std::int32_t const max_z) {
                auto const mask{static_cast<int>(spec.chunk_side - 1)};
                for (auto z{min_z}; z <= max_z; ++z) {
                    CellCoord const cell{x, y, z};
                    if (!entity_storage_.directory.has_chunk(cell) &&
                        !static_storage_.directory().has_chunk(cell)) {
                        z = std::min(max_z, z | mask);
                        continue;
                    }
                    trace_cell(cell);
                }
            }};
            auto const trace_yz_plane{
                [&](std::int32_t const x, CellCoord const min_cell, CellCoord const max_cell) {
                    auto const max_y{max_cell.y()};
                    for (auto y{min_cell.y()}; y <= max_y; ++y) {
                        trace_z_range(x, y, min_cell.z(), max_cell.z());
                    }
                }};
            auto const trace_x_range{[&](std::int32_t const min_x,
                                         std::int32_t const max_x,
                                         CellCoord const min_cell,
                                         CellCoord const max_cell) {
                for (auto x{min_x}; x <= max_x; ++x) {
                    trace_yz_plane(x, min_cell, max_cell);
                }
            }};
            auto const trace_y_range{[&](std::int32_t const x,
                                         std::int32_t const min_y,
                                         std::int32_t const max_y,
                                         std::int32_t const min_z,
                                         std::int32_t const max_z) {
                for (auto y{min_y}; y <= max_y; ++y) {
                    trace_z_range(x, y, min_z, max_z);
                }
            }};
            auto const get_padded_cell_range{[&](CellCoord const centre_cell) {
                CellCoord maximum;
                for (std::size_t axis{}; axis < 3; ++axis) {
                    maximum[axis] =
                        centre_cell[axis] +
                        std::min(cell_padding[axis], max_cell_coord[axis] - centre_cell[axis]);
                }
                return CellCoordBounds{component_max(centre_cell - cell_padding, CellCoord{}),
                                       maximum};
            }};

            auto [previous_min_cell, previous_max_cell]{get_padded_cell_range(current_cell)};
            trace_x_range(
                previous_min_cell.x(), previous_max_cell.x(), previous_min_cell, previous_max_cell);

            while (try_advance_traversal()) {
                auto const [min_cell, max_cell]{get_padded_cell_range(current_cell)};
                trace_x_range(min_cell.x(),
                              std::min(max_cell.x(), previous_min_cell.x() - 1),
                              min_cell,
                              max_cell);

                auto const overlap_min_x{std::max(min_cell.x(), previous_min_cell.x())};
                auto const overlap_max_x{std::min(max_cell.x(), previous_max_cell.x())};
                for (auto x{overlap_min_x}; x <= overlap_max_x; ++x) {
                    trace_y_range(x,
                                  min_cell.y(),
                                  std::min(max_cell.y(), previous_min_cell.y() - 1),
                                  min_cell.z(),
                                  max_cell.z());

                    auto const overlap_min_y{std::max(min_cell.y(), previous_min_cell.y())};
                    auto const overlap_max_y{std::min(max_cell.y(), previous_max_cell.y())};
                    for (auto y{overlap_min_y}; y <= overlap_max_y; ++y) {
                        trace_z_range(
                            x, y, min_cell.z(), std::min(max_cell.z(), previous_min_cell.z() - 1));
                        trace_z_range(
                            x, y, std::max(min_cell.z(), previous_max_cell.z() + 1), max_cell.z());
                    }

                    trace_y_range(x,
                                  std::max(min_cell.y(), previous_max_cell.y() + 1),
                                  max_cell.y(),
                                  min_cell.z(),
                                  max_cell.z());
                }

                trace_x_range(std::max(min_cell.x(), previous_max_cell.x() + 1),
                              max_cell.x(),
                              min_cell,
                              max_cell);
                previous_min_cell = min_cell;
                previous_max_cell = max_cell;
            }
        } else {
            while (true) {
                trace_cell(current_cell);
                if (!try_advance_traversal()) {
                    break;
                }
            }
        }

        if (std::isfinite(nearest_t)) {
            auto const location{start + delta * nearest_t};
            if (!is_position_in_bounds(half_size, location)) {
                continue;
            }

            set_vector(hit_locations, trace_index, location);
            hit_entities[trace_index] = nearest_entity;
            hit_static_indices[trace_index] = nearest_static_index;
            hit_flags[trace_index] = TraceHit{1};
        }
    }
}

}
