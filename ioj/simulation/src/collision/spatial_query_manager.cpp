#include "ioj/sim/collision/spatial_query_manager.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/collision/collision_types.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/collision/grid_traversal.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/player/player_spatial_data.h>
#include <ioj/sim/profiling.h>
#include <ioj/soa_permutation.h>
#include <ioj/vector_value_math.h>
#include <ioj/world_aabb.h>

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <memory_resource>
#include <numeric>
#include <utility>

namespace {
enum class QueryMode : std::uint8_t {
    HitEntity,
    ClearLine,
    TargetLineOfSight,
};

struct TraceRequest {
    ioj::vectors3f::ConstView start_locations{};
    ioj::vectors3f::ConstView end_locations{};
    ioj::Vector3f scalar_start{};
    std::span<ioj::sim::EntityId const> targets{};
    std::span<ioj::sim::EntityId const> ignored_entities{};
    std::span<ioj::sim::EntityId> out_entity_ids{};
    std::span<ioj::sim::LineQueryResult> out_flags{};
};

template <QueryMode Mode>
void trace_impl(ioj::sim::SpatialQueryManager const& queries,
                ioj::FrameMemoryResource* const scratch_resource,
                TraceRequest const& request) {
    auto const count{request.end_locations.num()};

    if constexpr (Mode == QueryMode::HitEntity) {
        assert(static_cast<std::size_t>(count) == request.out_entity_ids.size());
    } else if constexpr (Mode == QueryMode::ClearLine) {
        assert(static_cast<std::size_t>(count) == request.out_flags.size());
    } else if constexpr (Mode == QueryMode::TargetLineOfSight) {
        assert(static_cast<std::size_t>(count) == request.targets.size());
        assert(static_cast<std::size_t>(count) == request.out_flags.size());
    }

    ioj::sim::LineTraces traces{*scratch_resource};
    ioj::sim::TraceHits trace_hits{*scratch_resource};
    trace_hits.set_num(count);
    auto const hits{trace_hits.view()};
    auto const hit_flags{hits.hits()};
    auto const hit_entities{hits.entities()};

    auto const trace_view{[&] {
        if constexpr (Mode == QueryMode::TargetLineOfSight) {
            traces.set_num(count);
            auto const trace_columns{traces.view()};
            auto const starts{trace_columns.starts().resolve()};
            auto const ends{trace_columns.ends().resolve()};
            for (std::uint32_t i{}; i < count; ++i) {
                ioj::set_vector(starts, i, request.scalar_start);
                ioj::set_vector(ends, i, request.end_locations[i]);
            }
            return ioj::sim::LineTraceBatch{traces.const_view()};
        } else {
            return ioj::sim::LineTraceBatch{request.start_locations, request.end_locations};
        }
    }()};

    queries.trace_closest_lines(
        nullptr, {}, trace_view.starts, trace_view.ends, hits, request.ignored_entities);

    if constexpr (Mode == QueryMode::HitEntity) {
        for (std::uint32_t i{}; i < count; ++i) {
            request.out_entity_ids[i] = hit_entities[i];
        }
    } else if constexpr (Mode == QueryMode::ClearLine) {
        for (std::uint32_t i{}; i < count; ++i) {
            request.out_flags[i] =
                static_cast<ioj::sim::LineQueryResult>(hit_flags[i].value() == 0);
        }
    } else if constexpr (Mode == QueryMode::TargetLineOfSight) {
        for (std::uint32_t i{}; i < count; ++i) {
            request.out_flags[i] = static_cast<ioj::sim::LineQueryResult>(
                hit_flags[i].value() == 0 || hit_entities[i] == request.targets[i]);
        }
    }
}
}

namespace ioj::sim {

auto SpatialQueryManager::cell_entities(collision::CellCoord const cell_coord) const
    -> std::span<EntityId const> {
    assert(collision::is_cell_coord_in_bounds(spec_, cell_coord));
    auto const element{static_cast<std::size_t>(collision::to_index(spec_, cell_coord).value())};
    auto const count{entity_storage_.cell_counts[element]};
    if (count == 0) {
        return {};
    }

    return std::span{entity_storage_.entities}.subspan(
        static_cast<std::size_t>(entity_storage_.cell_offsets[element]), count);
}

template <typename IncludeEntity>
auto SpatialQueryManager::collect_entities_in_range(EntityTables const& tables,
                                                    PlayerSpatialData const& player,
                                                    Vector3f const origin,
                                                    float const radius,
                                                    std::span<EntityId> const out_entities,
                                                    IncludeEntity&& include_entity) const
    -> std::uint32_t {
    auto const absolute_radius{std::abs(radius)};
    auto const radius_extent{Vector3f{absolute_radius, absolute_radius, absolute_radius}};
    auto [min_coord, max_coord]{
        collision::to_cell_coord_bounds(spec_, origin - radius_extent, origin + radius_extent)};
    auto const max_grid_coord{spec_.ref().dimensions - 1};
    if (max_coord.x() < 0 || max_coord.y() < 0 || max_coord.z() < 0 ||
        min_coord.x() > max_grid_coord.x() || min_coord.y() > max_grid_coord.y() ||
        min_coord.z() > max_grid_coord.z()) {
        return 0;
    }

    min_coord = component_max(min_coord, collision::CellCoord{});
    max_coord = component_min(max_coord, max_grid_coord);

    auto const rows{tables.rows()};
    EnumArray<vectors3f::ConstView, EntityType> locations;
    for (auto const type : EnumTraits<EntityType>::values) {
        if (type != EntityType::PlayerShip) {
            locations[type] = tables.locations(type);
        }
    }
    auto const radius_squared{radius * radius};
    auto* const first{out_entities.data()};
    std::uint32_t count{};
    auto const max_x{max_coord.x()};
    auto const max_y{max_coord.y()};
    auto const max_z{max_coord.z()};

    for (auto x{min_coord.x()}; x <= max_x; ++x) {
        for (auto y{min_coord.y()}; y <= max_y; ++y) {
            for (auto z{min_coord.z()}; z <= max_z; ++z) {
                // Each grid coordinate selects a different cell.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
                for (auto const id : cell_entities({x, y, z})) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
                    if (!contains_entity(rows, player.id, id) || !include_entity(id)) {
                        continue;
                    }

                    auto const written_end{first + count};
                    if (std::find(first, written_end, id) != written_end) {
                        continue;
                    }

                    auto const type{id.entity_type()};
                    auto const position{
                        type == EntityType::PlayerShip
                            ? player.location
                            : locations[type][rows[entity_identity_offsets[type] + id.index()]]};
                    if (size_squared(position - origin) <= radius_squared) {
                        out_entities[count++] = id;
                        if (count == out_entities.size()) {
                            return count;
                        }
                    }
                }
            }
        }
    }

    return count;
}

/* **************************************** */
// Construction and setup
/* **************************************** */
SpatialQueryManager::SpatialQueryManager(collision::ValidCollisionGridSpec const spec,
                                         collision::EntityAABBs const& entity_bounds,
                                         std::pmr::memory_resource& memory)
    : spec_{spec}
    , entity_storage_{collision::num_cells(spec).value(), memory}
    , static_storage_{memory}
    , entity_aabbs_{entity_bounds} {
    for (auto const type : EnumTraits<EntityType>::values) {
        entity_radii_[type] = collision::get_entity_radius(entity_bounds, type);
    }
}

/* **************************************** */
// Batched line queries
/* **************************************** */
void SpatialQueryManager::trace_line_of_sight(vectors3f::ConstView const start_locations,
                                              vectors3f::ConstView const end_locations,
                                              std::span<EntityId> const out_entity_ids,
                                              FrameMemoryResource* const scratch_resource) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_line_of_sight");

    trace_impl<QueryMode::HitEntity>(*this,
                                     scratch_resource,
                                     {.start_locations = start_locations,
                                      .end_locations = end_locations,
                                      .out_entity_ids = out_entity_ids});
}

void SpatialQueryManager::has_line_of_sight_to_targets(
    Vector3f const& start_location,
    vectors3f::ConstView const end_locations,
    std::span<EntityId const> const targets,
    std::span<LineQueryResult> const has_los,
    FrameMemoryResource* const scratch_resource) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::has_line_of_sight_to_targets");

    trace_impl<QueryMode::TargetLineOfSight>(*this,
                                             scratch_resource,
                                             {.end_locations = end_locations,
                                              .scalar_start = start_location,
                                              .targets = targets,
                                              .out_flags = has_los});
}

void SpatialQueryManager::have_clear_lines(vectors3f::ConstView const start_locations,
                                           vectors3f::ConstView const end_locations,
                                           std::span<LineQueryResult> const clear_lines,
                                           FrameMemoryResource* const scratch_resource,
                                           std::span<EntityId const> const ignored_entities) const {
    trace_impl<QueryMode::ClearLine>(*this,
                                     scratch_resource,
                                     {.start_locations = start_locations,
                                      .end_locations = end_locations,
                                      .ignored_entities = ignored_entities,
                                      .out_flags = clear_lines});
}

void SpatialQueryManager::trace_closest_lines(
    EntityTables const* const tables,
    EntityId player_id,
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_closest_lines");

    LineTraceBatch const traces{start_locations, end_locations};
    if (ignored_entities.empty()) {
        trace_aabbs_impl<TraceKind::Line,
                         IgnoredEntityMode::None,
                         collision::TraceEntityFilter::None>(
            traces, out_hits, {}, {}, tables, player_id);
    } else {
        trace_aabbs_impl<TraceKind::Line,
                         IgnoredEntityMode::PerTrace,
                         collision::TraceEntityFilter::None>(
            traces, out_hits, ignored_entities, {}, tables, player_id);
    }
}

void SpatialQueryManager::sweep_closest_aabbs(
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    Vector3f const moving_half_extent,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities,
    collision::TraceEntityFilter const entity_filter) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::sweep_closest_aabbs");

    LineTraceBatch const centre_paths{start_locations, end_locations};
    assert(is_nonnegative_finite(moving_half_extent));

    auto const dispatch_filter{[&]<IgnoredEntityMode IgnoredMode>() {
        switch (entity_filter) {
            case collision::TraceEntityFilter::None:
                trace_aabbs_impl<TraceKind::Sweep, IgnoredMode, collision::TraceEntityFilter::None>(
                    centre_paths, out_hits, ignored_entities, moving_half_extent, nullptr, {});
                return;
            case collision::TraceEntityFilter::ExcludeFighters:
                trace_aabbs_impl<TraceKind::Sweep,
                                 IgnoredMode,
                                 collision::TraceEntityFilter::ExcludeFighters>(
                    centre_paths, out_hits, ignored_entities, moving_half_extent, nullptr, {});
                return;
        }
    }};

    if (ignored_entities.empty()) {
        dispatch_filter.template operator()<IgnoredEntityMode::None>();
    } else {
        dispatch_filter.template operator()<IgnoredEntityMode::PerTrace>();
    }
}

template <SpatialQueryManager::TraceKind Kind,
          SpatialQueryManager::IgnoredEntityMode IgnoredMode,
          collision::TraceEntityFilter EntityFilter>
void SpatialQueryManager::trace_aabbs_impl(LineTraceBatch const traces,
                                           TraceHits::CompactView const hits,
                                           std::span<EntityId const> const ignored_entities,
                                           Vector3f const moving_half_extent,
                                           EntityTables const* const tables,
                                           EntityId player_id) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_aabbs_impl");

    traces.validate();
    hits.validate();
    assert(traces.num() == hits.num());
    if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
        assert(ignored_entities.size() == static_cast<std::size_t>(traces.num()));
    }

    if (traces.num() == 0) {
        return;
    }

    auto const spec{grid_spec()};
    auto const max_cell_coord{spec.dimensions - 1};
    auto const static_aabbs{static_storage_.aabbs().const_view()};
    auto const entity_aabbs{entity_storage_.aabbs.const_view()};
    auto const static_min_points{static_aabbs.min_points().resolve()};
    auto const static_max_points{static_aabbs.max_points().resolve()};
    auto const entity_min_points{entity_aabbs.min_points().resolve()};
    auto const entity_max_points{entity_aabbs.max_points().resolve()};

    collision::CellCoord cell_padding{};
    if constexpr (Kind == TraceKind::Sweep) {
        cell_padding = collision::CellCoord{ceil(moving_half_extent / spec.cell_dimensions)};
    }

    auto const hit_locations{hits.locations().resolve()};
    auto const hit_flags{hits.hits()};
    auto const hit_entities{hits.entities()};
    auto const half_size{collision::grid_half_size(spec)};
    auto const rows{tables ? tables->rows() : std::span<std::uint32_t const>{}};
    auto const trace_count{traces.num()};
    for (std::uint32_t trace_index{}; trace_index < trace_count; ++trace_index) {
        auto const output_index{static_cast<std::size_t>(trace_index)};
        hit_flags[output_index] = TraceHit{};
        hit_entities[output_index] = EntityId{};

        auto const start{traces.starts[trace_index]};
        auto const end{traces.ends[trace_index]};
        auto const delta{end - start};
        collision::GridTraversal traversal;
        if (!collision::GridTraversal::create(spec_, start, end, traversal)) {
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
                return collision::sweep_aabb(
                    start, inverse_delta, delta, minimum, maximum, moving_half_extent);
            } else {
                return collision::trace_aabb(start, inverse_delta, delta, minimum, maximum);
            }
        }};

        auto nearest_t{collision::no_trace_hit};
        EntityId nearest_entity;
        EntityId ignored_entity{};
        if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
            ignored_entity = ignored_entities[output_index];
        }

        auto const trace_cell{[&](collision::CellIndex::value_type const cell_index) {
            auto const element{static_cast<std::size_t>(cell_index)};
            auto const count{entity_storage_.cell_counts[element]};
            auto const entity_count{static_cast<std::uint32_t>(count)};
            if (entity_count > 0) {
                auto const entities{std::span{entity_storage_.entities}.subspan(
                    static_cast<std::size_t>(entity_storage_.cell_offsets[element]), count)};
                auto const aabb_offset{entity_storage_.cell_offsets[element]};
                for (std::uint32_t entity_index{}; entity_index < entity_count; ++entity_index) {
                    auto const entity{entities[static_cast<std::size_t>(entity_index)]};
                    auto const id{entity};
                    if (tables && !contains_entity(rows, player_id, id)) {
                        continue;
                    }
                    if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
                        if (id == ignored_entity) {
                            continue;
                        }
                    }
                    if constexpr (EntityFilter == collision::TraceEntityFilter::ExcludeFighters) {
                        if (id.entity_type() == EntityType::Fighter) {
                            continue;
                        }
                    }

                    auto const aabb_index{aabb_offset + entity_index};
                    auto const hit_t{
                        query_aabb(entity_min_points[aabb_index], entity_max_points[aabb_index])};
                    if (hit_t < nearest_t) {
                        nearest_t = hit_t;
                        nearest_entity = id;
                    }
                }
            }

            auto const static_indices{static_storage_.aabb_indices_for_cell(
                collision::CellIndex{static_cast<collision::CellIndex::value_type>(cell_index)})};
            for (auto const static_index : static_indices) {
                auto const hit_t{
                    query_aabb(static_min_points[static_index], static_max_points[static_index])};
                if (hit_t < nearest_t) {
                    nearest_t = hit_t;
                    nearest_entity = EntityId{};
                }
            }
        }};

        auto const try_advance_traversal{[&] {
            if (!traversal.advance()) {
                return false;
            }
            current_cell = traversal.current_cell();
            return true;
        }};

        if constexpr (Kind == TraceKind::Sweep) {
            auto const get_padded_cell_range{[&](collision::CellCoord const centre_cell) {
                return collision::CellCoordBounds{
                    component_max(centre_cell - cell_padding, collision::CellCoord{}),
                    component_min(centre_cell + cell_padding, max_cell_coord)};
            }};
            auto const contains{
                [](collision::CellCoordBounds const bounds, collision::CellCoord const cell) {
                    return bounds.min.x() <= cell.x() && cell.x() <= bounds.max.x() &&
                           bounds.min.y() <= cell.y() && cell.y() <= bounds.max.y() &&
                           bounds.min.z() <= cell.z() && cell.z() <= bounds.max.z();
                }};

            collision::CellCoordBounds previous_bounds{{}, {-1, -1, -1}};
            do {
                auto const bounds{get_padded_cell_range(current_cell)};
                auto const max_x{bounds.max.x()};
                auto const max_y{bounds.max.y()};
                auto const max_z{bounds.max.z()};
                for (auto z{bounds.min.z()}; z <= max_z; ++z) {
                    for (auto y{bounds.min.y()}; y <= max_y; ++y) {
                        for (auto x{bounds.min.x()}; x <= max_x; ++x) {
                            collision::CellCoord const cell{x, y, z};
                            if (!contains(previous_bounds, cell)) {
                                trace_cell(collision::to_index(spec, cell).value());
                            }
                        }
                    }
                }

                previous_bounds = bounds;
            } while (try_advance_traversal());
        } else {
            while (true) {
                trace_cell(collision::to_index(spec, current_cell).value());
                if (!try_advance_traversal()) {
                    break;
                }
            }
        }

        if (std::isfinite(nearest_t)) {
            auto const location{start + delta * nearest_t};
            if (!collision::is_position_in_bounds(half_size, location)) {
                continue;
            }

            set_vector(hit_locations, trace_index, location);
            hit_entities[trace_index] = nearest_entity;
            hit_flags[trace_index] = TraceHit{1};
        }
    }
}

/* **************************************** */
// Scalar and entity queries
/* **************************************** */
auto SpatialQueryManager::collect_non_team_entities_in_range(
    EntityTables const& tables,
    PlayerSpatialData const& player,
    Vector3f const& origin,
    Team const team,
    float const radius,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_non_team_entities_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    auto const teams{tables.teams()};
    {
        SANDBOX_PROFILE_SCOPE(
            "Sandbox::SpatialQueryManager::collect_non_team_entities_in_range::loop");
        return collect_entities_in_range(
            tables, player, origin, radius, out_entities, [&](EntityId id) {
                return !is_team_agent(id.entity_type()) || teams[team_agent_index(id)] != team;
            });
    }
}

auto SpatialQueryManager::collect_entities_of_type_in_range(
    EntityTables const& tables,
    PlayerSpatialData const& player,
    Vector3f const& origin,
    EntityType const entity_type,
    float const radius,
    EntityId const ignored_entity,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_entities_of_type_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    return collect_entities_in_range(tables,
                                     player,
                                     origin,
                                     radius,
                                     out_entities,
                                     [entity_type, ignored_entity](EntityId const id) {
                                         return id != ignored_entity &&
                                                id.entity_type() == entity_type;
                                     });
}

void SpatialQueryManager::are_spheres_in_bounds(
    vectors3f::ConstView const centres,
    float const radius,
    std::span<collision::SphereInBoundsResult> const out_results) const {
    collision::are_spheres_in_bounds(spec_, centres, radius, out_results);
}

auto SpatialQueryManager::entity_type_radius(EntityType const entity_type) const noexcept -> float {
    return entity_radii_[entity_type];
}

auto SpatialQueryManager::entity_type_radii() const noexcept -> EntityTypeRadii const& {
    return entity_radii_;
}

/* **************************************** */
// Collision and spatial-index lifecycle
/* **************************************** */
void SpatialQueryManager::set_static_collision(collision::WorldAABBs bounds,
                                               std::pmr::memory_resource& scratch) {
    static_storage_.rebuild(spec_, std::move(bounds), scratch);
}

void SpatialQueryManager::refresh_spatial_index(EntityTables const& tables,
                                                PlayerSpatialData const& player) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::refresh_spatial_index");
    using enum EntityType;
    std::array const batches{
        collision::collision_batch(tables, Mine),
        collision::collision_batch(tables, Missile),
        collision::collision_batch(tables, CapitalShip),
        collision::collision_batch(tables, Turret),
        collision::collision_batch(tables, Fighter),
    };

    begin_entity_grid();
    auto& storage{entity_storage_};
    auto const healths{tables.healths()};
    std::uint64_t max_entity_count{player.id.is_valid() ? 1u : 0u};
    for (auto const& batch : batches) {
        max_entity_count += batch.ids.size();
    }

    assert(max_entity_count <= collision::EntityCellData::max_capacity);
    storage.rebuild_entity_data.add_uninitialised(static_cast<std::uint32_t>(max_entity_count));
    auto const output{storage.rebuild_entity_data.view().resolve()};
    collision::EntityAabbRow output_row{};

    auto const append{[&](EntityId id, Vector3f location, Quaternion4f orientation) {
        auto const type{id.entity_type()};
        auto& rows{storage.bounds_by_id[type]};
        if (id.index() >= rows.size()) {
            rows.resize(id.index() + 1, collision::invalid_entity_aabb_row);
        }
        rows[id.index()] = output_row;
        write_entity_bounds(
            output,
            output_row++,
            id,
            collision::make_entity_world_bounds(entity_aabbs_, type, location, orientation));
    }};

    if (player.id.is_valid()) {
        append(player.id, player.location, player.orientation);
    }
    for (auto const& batch : batches) {
        auto const count{batch.ids.size()};
        assert(count == batch.locations.num());
        for (std::uint32_t i{}; i < count; ++i) {
            auto const id{batch.ids[i]};
            if (is_team_agent(id.entity_type()) && is_dead(healths[team_agent_index(id)])) {
                continue;
            }
            append(id,
                   batch.locations[i],
                   batch.orientations.is_empty() ? Quaternion4f{} : batch.orientations[i]);
        }
    }

    storage.rebuild_entity_data.set_num(output_row);
    finish_entity_grid();
}

void SpatialQueryManager::begin_entity_grid() {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::begin_entity_grid");
    auto& storage{entity_storage_};

    for (auto const encoded_cell_index : storage.non_empty_cell_indices) {
        auto const cell_index{encoded_cell_index.value()};
        storage.cell_counts[static_cast<std::size_t>(cell_index)] = 0;
    }

    storage.non_empty_cell_indices.clear();
    storage.rebuild_entity_data.reset();
}

void SpatialQueryManager::write_entity_bounds(collision::entity_cell_data::View const& output,
                                              collision::EntityAabbRow const output_row,
                                              EntityId const id,
                                              WorldAABB const bounds) {
    auto const spec{grid_spec()};
    auto& storage{entity_storage_};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};
    auto const entity_type{id.entity_type()};
    auto const [min_coord,
                max_coord]{collision::to_cell_coord_bounds(spec, bounds.min, bounds.max)};
    if (!collision::is_cell_coord_in_bounds(spec, min_coord) ||
        !collision::is_cell_coord_in_bounds(spec, max_coord)) {
        fatal_error(std::format("Collision-grid entity ID {} type {} has world AABB {} through {}, "
                                "cell AABB {} through {}, outside grid dimensions {}",
                                id.raw_value(),
                                std::to_underlying(entity_type),
                                bounds.min,
                                bounds.max,
                                min_coord,
                                max_coord,
                                spec.dimensions));
    }

    output.set(output_row, bounds.min, bounds.max, min_coord, max_coord, id);

    auto plane_index{min_coord.x() + min_coord.y() * row_stride + min_coord.z() * plane_stride};
    auto const max_x{max_coord.x()};
    auto const max_y{max_coord.y()};
    auto const max_z{max_coord.z()};
    for (auto z{min_coord.z()}; z <= max_z; ++z) {
        auto row_index{plane_index};
        for (auto y{min_coord.y()}; y <= max_y; ++y) {
            auto cell_index{row_index};
            for (auto x{min_coord.x()}; x <= max_x; ++x, ++cell_index) {
                auto& count{storage.cell_counts[static_cast<std::size_t>(cell_index)]};
                if (count == 0) {
                    storage.non_empty_cell_indices.emplace_back(
                        static_cast<collision::CellIndex::value_type>(cell_index));
                }
                ++count;
            }
            row_index += row_stride;
        }
        plane_index += plane_stride;
    }
}

void SpatialQueryManager::finish_entity_grid() {
    auto const spec{grid_spec()};
    auto& storage{entity_storage_};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};
    {
        SANDBOX_PROFILE_SCOPE("calculate entity cell offsets");

        collision::CollisionGridEntityStorage::CellEntryOffset entry_count{};
        for (auto const encoded_cell_index : storage.non_empty_cell_indices) {
            auto const cell_index{encoded_cell_index.value()};
            auto const element{static_cast<std::size_t>(cell_index)};
            storage.cell_offsets[element] = entry_count;
            storage.cell_write_indices[element] = entry_count;
            entry_count += storage.cell_counts[element];
        }

        storage.aabbs.reset();
        storage.aabbs.add_uninitialised(entry_count);
        storage.entities.resize(static_cast<std::size_t>(entry_count));
    }

    {
        SANDBOX_PROFILE_SCOPE("scatter entities");

        auto const rebuild_entity_data{storage.rebuild_entity_data.const_view()};
        auto const entity_count{rebuild_entity_data.num()};

        auto const output{storage.aabbs.view()};
        auto const min_points{rebuild_entity_data.min_points().resolve()};
        auto const max_points{rebuild_entity_data.max_points().resolve()};
        auto const min_cells{rebuild_entity_data.min_cells().resolve()};
        auto const max_cells{rebuild_entity_data.max_cells().resolve()};
        auto const output_min_points{output.min_points().resolve()};
        auto const output_max_points{output.max_points().resolve()};
        auto const entity_ids{rebuild_entity_data.entity_ids()};

        for (std::uint32_t entity_index{}; entity_index < entity_count; ++entity_index) {
            auto const min_cell{min_cells[entity_index]};
            auto const max_cell{max_cells[entity_index]};
            auto const min_point{min_points[entity_index]};
            auto const max_point{max_points[entity_index]};

            auto plane_index{min_cell.x() + min_cell.y() * row_stride +
                             min_cell.z() * plane_stride};
            auto const max_x{max_cell.x()};
            auto const max_y{max_cell.y()};
            auto const max_z{max_cell.z()};
            for (auto z{min_cell.z()}; z <= max_z; ++z) {
                auto row_index{plane_index};
                for (auto y{min_cell.y()}; y <= max_y; ++y) {
                    auto cell_index{row_index};
                    for (auto x{min_cell.x()}; x <= max_x; ++x, ++cell_index) {
                        auto& write_index{
                            storage.cell_write_indices[static_cast<std::size_t>(cell_index)]};
                        auto const destination{write_index++};
                        storage.entities[static_cast<std::size_t>(destination)] =
                            entity_ids[entity_index];
                        output_min_points.set(destination, min_point);
                        output_max_points.set(destination, max_point);
                    }
                    row_index += row_stride;
                }
                plane_index += plane_stride;
            }
        }
    }
}

auto SpatialQueryManager::gather_bounds(EntityTables const& tables,
                                        EntityRuns const& batch,
                                        std::span<EntityId> ids,
                                        std::span<WorldAABB> bounds) const -> std::uint32_t {
    auto const built{entity_collision_bounds()};
    auto const built_ids{built.entity_ids()};
    auto const mins{built.min_points().resolve()};
    auto const maxs{built.max_points().resolve()};
    auto const entity_rows{tables.rows()};
    std::uint32_t count{};
    for (auto const& run : batch.populated()) {
        auto const& rows{entity_storage_.bounds_by_id[run.type]};
        EntityId previous{};
        auto const collect{[&](EntityId id) {
            if (id == previous || id.index() >= rows.size()) {
                return;
            }
            previous = id;
            auto const row{rows[id.index()]};
            if (row < built_ids.size() && built_ids[row] == id) {
                ids[count] = id;
                bounds[count++] = {mins[row], maxs[row]};
            }
        }};
        if (run.type == EntityType::PlayerShip) {
            collect(run.ids.front());
        } else {
            for (auto const id : run.ids) {
                if (contains_entity(entity_rows, {}, id)) {
                    collect(id);
                }
            }
        }
    }
    return count;
}

template <bool Write>
auto SpatialQueryManager::overlaps_impl(WorldAABB const& query_bounds,
                                        EntityId const ignored_entity,
                                        collision::OverlapEntryCount& out_count,
                                        std::span<EntityId> const out_entities) const -> bool {
    collision::OverlapEntryCount dynamic_count{};
    bool overlaps_static{};
    auto const spec{spec_.get()};
    auto const [min_coord, max_coord]{
        collision::to_cell_coord_bounds(spec, query_bounds.min, query_bounds.max)};
    assert(collision::is_cell_coord_in_bounds(spec, min_coord) &&
           collision::is_cell_coord_in_bounds(spec, max_coord));

    auto const overlaps_query{
        [&query_bounds](Vector3f const candidate_min, Vector3f const candidate_max) {
            return query_bounds.min.x() <= candidate_max.x() &&
                   query_bounds.max.x() >= candidate_min.x() &&
                   query_bounds.min.y() <= candidate_max.y() &&
                   query_bounds.max.y() >= candidate_min.y() &&
                   query_bounds.min.z() <= candidate_max.z() &&
                   query_bounds.max.z() >= candidate_min.z();
        }};
    vectors3f::ConstView static_min_points{};
    vectors3f::ConstView static_max_points{};
    if constexpr (!Write) {
        auto const static_aabbs{static_storage_.aabbs().const_view()};
        static_min_points = static_aabbs.min_points().resolve();
        static_max_points = static_aabbs.max_points().resolve();
    }

    auto const entity_aabbs{entity_storage_.aabbs.const_view()};
    auto const entity_min_points{entity_aabbs.min_points().resolve()};
    auto const entity_max_points{entity_aabbs.max_points().resolve()};

    auto const dimensions{spec.dimensions};
    auto const row_stride{dimensions.x()};
    auto const plane_stride{row_stride * dimensions.y()};

    auto const entity_storage_view{std::span{entity_storage_.entities}};
    auto plane_index{min_coord.x() + min_coord.y() * row_stride + min_coord.z() * plane_stride};
    auto const max_x{max_coord.x()};
    auto const max_y{max_coord.y()};
    auto const max_z{max_coord.z()};
    for (auto z{min_coord.z()}; z <= max_z; ++z) {
        auto row_index{plane_index};
        for (auto y{min_coord.y()}; y <= max_y; ++y) {
            auto cell_index{row_index};
            for (auto x{min_coord.x()}; x <= max_x; ++x, ++cell_index) {
                auto const element{static_cast<std::size_t>(cell_index)};
                auto const count{entity_storage_.cell_counts[element]};
                auto const entity_count{static_cast<std::uint32_t>(count)};
                if (entity_count > 0) {
                    // Each cell selects a distinct entity range.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
                    auto const entities{entity_storage_view.subspan(
                        static_cast<std::size_t>(entity_storage_.cell_offsets[element]), count)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
                    auto const aabb_offset{entity_storage_.cell_offsets[element]};

                    for (std::uint32_t entity_index{}; entity_index < entity_count;
                         ++entity_index) {
                        auto const entity{entities[static_cast<std::size_t>(entity_index)]};
                        auto const id{entity};
                        if (id == ignored_entity) {
                            continue;
                        }

                        auto const aabb_index{aabb_offset + entity_index};
                        if (overlaps_query(entity_min_points[aabb_index],
                                           entity_max_points[aabb_index])) {
                            if constexpr (Write) {
                                assert(dynamic_count < out_entities.size());
                                out_entities[dynamic_count] = id;
                            }
                            ++dynamic_count;
                        }
                    }
                }

                if constexpr (!Write) {
                    if (overlaps_static) {
                        continue;
                    }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
                    auto const static_indices{
                        static_storage_.aabb_indices_for_cell(collision::CellIndex{
                            static_cast<collision::CellIndex::value_type>(cell_index)})};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
                    for (auto const static_index : static_indices) {
                        if (overlaps_query(static_min_points[static_index],
                                           static_max_points[static_index])) {
                            overlaps_static = true;
                            break;
                        }
                    }
                }
            }
            row_index += row_stride;
        }
        plane_index += plane_stride;
    }

    out_count = dynamic_count;
    return overlaps_static;
}
void SpatialQueryManager::detect_overlaps(EntityTables const& lookups,
                                          std::span<EntityId const> const overlap_candidates,
                                          collision::EntityEntityOverlaps& entity_overlaps,
                                          FrameArray<EntityId>& static_overlaps,
                                          FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::detect_overlaps");

    if (overlap_candidates.empty()) {
        entity_overlaps.reset();
        static_overlaps.clear();
        return;
    }

    assert(std::in_range<std::uint32_t>(overlap_candidates.size()));
    auto const candidate_count{static_cast<std::uint32_t>(overlap_candidates.size())};
    FrameArray<WorldAABB> bounds{scratch_resource};
    bounds.set_num(candidate_count);

    FrameArray<EntityId> sorted{scratch_resource};
    sorted.set_num(candidate_count);
    std::ranges::copy(overlap_candidates, sorted.begin());
    if (!std::ranges::is_sorted(sorted)) {
        std::ranges::sort(sorted);
    }
    auto const valid_count{gather_bounds(lookups, EntityRuns{sorted}, sorted, bounds)};

    FrameArray<collision::OverlapEntryCount> counts{scratch_resource};
    FrameArray<collision::OverlapEntryCount> offsets{scratch_resource};
    counts.set_num(valid_count);
    offsets.set_num(valid_count);
    static_overlaps.set_num(valid_count);

    constexpr std::uint32_t grain_size{64};
    auto const range{oneapi::tbb::blocked_range<std::uint32_t>{0, valid_count, grain_size}};
    {
        SANDBOX_PROFILE_SCOPE("overlap_count");
        oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
            SANDBOX_PROFILE_SCOPE("overlap_count_chunk");
            auto const end{chunk.end()};
            for (auto index{chunk.begin()}; index < end; ++index) {
                auto const id{sorted[index]};
                auto const overlaps_static{
                    overlaps_impl<false>(bounds[index], id, counts[index], {})};
                static_overlaps[index] = overlaps_static ? id : EntityId{};
            }
        });
    }

    {
        SANDBOX_PROFILE_SCOPE("overlap_output_setup");
        std::uint64_t entity_total{};
        std::uint32_t static_count{};
        for (std::uint32_t index{}; index < valid_count; ++index) {
            offsets[index] = static_cast<collision::OverlapEntryCount>(entity_total);
            entity_total += counts[index];
            assert(std::in_range<std::int32_t>(entity_total));

            auto const id{static_overlaps[index]};
            if (id.is_valid()) {
                static_overlaps[static_count++] = id;
            }
        }

        entity_overlaps.set_num(static_cast<collision::OverlapEntryCount>(entity_total));
        static_overlaps.set_num(static_count);
    }

    if (entity_overlaps.is_empty()) {
        return;
    }

    auto const entity_output{entity_overlaps.view()};
    auto const first_entity_output{entity_output.first_entities()};
    auto const second_entity_output{entity_output.second_entities()};
    {
        SANDBOX_PROFILE_SCOPE("overlap_fill");
        oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
            SANDBOX_PROFILE_SCOPE("overlap_fill_chunk");
            auto const end{chunk.end()};
            for (auto index{chunk.begin()}; index < end; ++index) {
                auto const count{counts[index]};
                if (count == 0) {
                    continue;
                }

                auto const id{sorted[index]};
                auto const offset{offsets[index]};
                auto const first_entities{first_entity_output.subspan(offset, count)};
                auto const second_entities{second_entity_output.subspan(offset, count)};

                collision::OverlapEntryCount written{};
                overlaps_impl<true>(bounds[index], id, written, first_entities);
                assert(written == first_entities.size());

                for (collision::OverlapEntryCount pair{}; pair < count; ++pair) {
                    auto const other{first_entities[pair]};
                    first_entities[pair] = std::min(id, other);
                    second_entities[pair] = std::max(id, other);
                }
            }
        });
    }

    finalize_overlaps(entity_overlaps, scratch_resource);
}

void SpatialQueryManager::finalize_overlaps(collision::EntityEntityOverlaps& entity_overlaps,
                                            FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::finalize_overlaps");
    auto const entity_overlap_count{entity_overlaps.num()};
    if (entity_overlap_count < 2) {
        return;
    }

    auto const entity_columns{entity_overlaps.view()};
    auto const first_entities{entity_columns.first_entities()};
    auto const second_entities{entity_columns.second_entities()};

    FrameArray<std::int32_t> sort_indices{scratch_resource};
    sort_indices.set_num(entity_overlap_count);
    auto const indices{sort_indices.view()};
    std::iota(indices.begin(), indices.end(), 0);
    std::ranges::sort(indices, [&](std::int32_t const lhs, std::int32_t const rhs) {
        auto const lhs_first{first_entities[lhs]};
        auto const rhs_first{first_entities[rhs]};
        return lhs_first < rhs_first ||
               (lhs_first == rhs_first && second_entities[lhs] < second_entities[rhs]);
    });
    apply_permutation(first_entities, indices);
    apply_permutation(second_entities, indices);

    collision::OverlapEntryCount write_index{1};
    for (collision::OverlapEntryCount read_index{1}; read_index < entity_overlap_count;
         ++read_index) {
        if (first_entities[read_index] == first_entities[write_index - 1] &&
            second_entities[read_index] == second_entities[write_index - 1]) {
            continue;
        }
        entity_overlaps.copy_element(write_index, entity_columns, read_index);
        ++write_index;
    }
    entity_overlaps.set_num(write_index);
}

auto SpatialQueryManager::entity_collision_bounds() const
    -> collision::EntityCellData::CompactConstView {
    return entity_storage_.rebuild_entity_data.const_view();
}

auto SpatialQueryManager::static_collision_bounds() const
    -> collision::WorldAABBs::CompactConstView {
    return static_storage_.aabbs().const_view();
}

}
