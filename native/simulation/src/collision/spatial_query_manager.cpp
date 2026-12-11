#include "ioj/sim/collision/spatial_query_manager.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/settings/geometry_shapes.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <ioj/sim/infrastructure/resource_building_mode.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/turrets/sim.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory_resource>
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
void trace_impl(ioj::sim::collision::CollisionUniformGrid const& uniform_grid,
                ioj::sim::EntityLookupTables const& live_lookups,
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
            auto const starts{trace_columns.view_starts().resolve()};
            auto const ends{trace_columns.view_ends().resolve()};
            for (std::uint32_t i{}; i < count; ++i) {
                ioj::set_vector(starts, i, request.scalar_start);
                ioj::set_vector(ends, i, request.end_locations[i]);
            }
            return ioj::sim::LineTraceBatch{traces.const_view()};
        } else {
            return ioj::sim::LineTraceBatch{request.start_locations, request.end_locations};
        }
    }()};

    uniform_grid.trace_aabbs(trace_view, hits, request.ignored_entities, &live_lookups);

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
            auto const target{request.targets[i]};
            request.out_flags[i] = static_cast<ioj::sim::LineQueryResult>(
                (hit_flags[i].value() == 0 || hit_entities[i] == target) && target.is_valid() &&
                live_lookups.has_live_handle(target));
        }
    }
}

void validate_grid_for_range_query(ioj::sim::collision::CollisionUniformGrid const& grid,
                                   ioj::Vector3f const& origin,
                                   float const radius) {
    if (!grid.is_configured()) {
        ioj::fatal_error(std::format(
            "Cannot query unconfigured grid: origin=({}, {}, {}), radius={}, dimensions={}",
            origin.x(),
            origin.y(),
            origin.z(),
            radius,
            ioj::sim::collision::CollisionUniformGrid::to_string(grid.grid_dims())));
    }
}
}

namespace ioj::sim {
namespace {
auto hostile_filter(TeamRelationships const& relationships, Team const team) {
    return [&relationships, team](EntityId id, EntityInstanceHandle handle) {
        return !is_unowned(id.entity_type()) && id.entity_type() != EntityType::Missile &&
               relationships.hostile(team, handle.team());
    };
}

template <typename Position, typename Scalar, typename IncludeEntity, typename AcceptResult>
auto collect_range(collision::CollisionUniformGrid const& grid,
                   EntityLookupTables const& lookups,
                   LocationTable const& locations,
                   Position const origin,
                   Scalar const radius,
                   Scalar const grid_radius,
                   std::span<EntityId> const out_entities,
                   IncludeEntity&& include_entity,
                   AcceptResult&& accept_result) -> std::uint32_t {
    if (out_entities.empty()) {
        return 0;
    }

    auto const radius_extent{Position{grid_radius, grid_radius, grid_radius}};
    auto [min_coord, max_coord]{grid.to_cell_coord_bounds(Vector3f{origin - radius_extent},
                                                          Vector3f{origin + radius_extent})};
    auto const max_grid_coord{grid.max_grid_coord()};
    if (max_coord.x() < 0 || max_coord.y() < 0 || max_coord.z() < 0 ||
        min_coord.x() > max_grid_coord.x() || min_coord.y() > max_grid_coord.y() ||
        min_coord.z() > max_grid_coord.z()) {
        return 0;
    }

    min_coord = component_max(min_coord, collision::CellCoord{});
    max_coord = component_min(max_coord, max_grid_coord);

    auto const radius_squared{radius * radius};
    EnumArray<std::span<EntityInstanceHandle const>, EntityType> handles;
    EnumArray<LocationTable::const_view_type, EntityType> location_views;
    for (auto const type : EnumTraits<EntityType>::values) {
        // Bind each type's table once before scanning.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        handles[type] = lookups.for_type(type).entries();
        location_views[type] = locations.const_view(type);
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    }
    std::uint32_t count{};
    collision::visit_populated_cells<0, 2>(
        min_coord,
        max_coord,
        grid.spec().chunk_side,
        [&](collision::CellCoord chunk) { return grid.has_dynamic_chunk(chunk); },
        [&](collision::CellCoord cell) {
    // Each grid coordinate selects a different cell.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
            for (auto const id : grid.cell_entities(cell)) {
                // Select the candidate type's already-bound lookup span.
                auto const handle{handles[id.entity_type()][id.index()]};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
                if (!handle.is_valid() || !include_entity(id, handle)) {
                    continue;
                }

                // Select the candidate type's already-bound location view.
                if (size_squared(Position{location_views[id.entity_type()][id]} - origin) <=
                        radius_squared &&
                    accept_result(id, count)) {
                    out_entities[count++] = id;
                    if (count == out_entities.size()) {
                        return false;
                    }
                }
            }
            return true;
        });
    return count;
}

template <typename IncludeEntity>
auto collect_entities_in_range(collision::CollisionUniformGrid const& grid,
                               EntityLookupTables const& lookups,
                               LocationTable const& locations,
                               Vector3f const origin,
                               float const radius,
                               std::span<EntityId> const out_entities,
                               IncludeEntity&& include_entity) -> std::uint32_t {
    return collect_range(grid,
                         lookups,
                         locations,
                         origin,
                         radius,
                         std::abs(radius),
                         out_entities,
                         include_entity,
                         [out_entities](EntityId id, std::uint32_t count) {
                             return !std::ranges::contains(out_entities.first(count), id);
                         });
}
} // namespace

/* **************************************** */
// Construction and setup
/* **************************************** */
void SpatialQueryManager::initialise(collision::CollisionGridSpec const grid_spec,
                                     collision::EntityAABBs const& entity_bounds) {
    collision_system_.initialise(grid_spec, entity_bounds);

    // The chunk index contains hulls. Include the closest hull point even when the mesh
    // pivot lies outside the local box, for any orientation of that box.
    auto const pivot_distance = [](settings::MeshBounds const bounds) {
        auto const outside{component_max(abs(bounds.centre) - bounds.half_extents, Vector3f{})};
        return std::sqrt(size_squared(Vector3d{outside}));
    };
    pivot_query_padding_ = std::max(
        pivot_distance(entity_bounds.mesh_bounds(EntityType::PowerNode, PowerNodeMode::Relay)),
        pivot_distance(entity_bounds.mesh_bounds(EntityType::ResourceBuilding,
                                                 PowerNodeMode::Generator,
                                                 ResourceBuildingMode::Producer)));
    for (auto const type : EnumTraits<EntityType>::values) {
        entity_radii_[type] = collision::get_entity_radius(entity_bounds, type);
        pivot_query_padding_ =
            std::max(pivot_query_padding_, pivot_distance(entity_bounds.mesh_bounds(type)));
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

    trace_impl<QueryMode::HitEntity>(collision_system_.uniform_grid_,
                                     tables_->lookups,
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
    FrameMemoryResource* const scratch_resource,
    std::span<EntityId const> const ignored_entities) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::has_line_of_sight_to_targets");

    trace_impl<QueryMode::TargetLineOfSight>(collision_system_.uniform_grid_,
                                             tables_->lookups,
                                             scratch_resource,
                                             {.end_locations = end_locations,
                                              .scalar_start = start_location,
                                              .targets = targets,
                                              .ignored_entities = ignored_entities,
                                              .out_flags = has_los});
}

void SpatialQueryManager::have_clear_lines(vectors3f::ConstView const start_locations,
                                           vectors3f::ConstView const end_locations,
                                           std::span<LineQueryResult> const clear_lines,
                                           FrameMemoryResource* const scratch_resource,
                                           std::span<EntityId const> const ignored_entities) const {
    trace_impl<QueryMode::ClearLine>(collision_system_.uniform_grid_,
                                     tables_->lookups,
                                     scratch_resource,
                                     {.start_locations = start_locations,
                                      .end_locations = end_locations,
                                      .ignored_entities = ignored_entities,
                                      .out_flags = clear_lines});
}

void SpatialQueryManager::trace_closest_lines(
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_closest_lines");

    auto const traces{LineTraceBatch{start_locations, end_locations}};
    collision_system_.uniform_grid_.trace_aabbs(
        traces, out_hits, ignored_entities, &tables_->lookups);
}

void SpatialQueryManager::sweep_closest_aabbs(
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    Vector3f const moving_half_extent,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities,
    collision::TraceEntityFilter const entity_filter,
    std::span<EntityId const> const ignored_launchers) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::sweep_closest_aabbs");

    collision_system_.uniform_grid_.sweep_aabbs(LineTraceBatch{start_locations, end_locations},
                                                moving_half_extent,
                                                out_hits,
                                                ignored_entities,
                                                entity_filter,
                                                ignored_launchers,
                                                &tables_->lookups);
}

/* **************************************** */
// Scalar and entity queries
/* **************************************** */
auto SpatialQueryManager::range_query_capacity(EntityLookupTables const& lookups) noexcept
    -> std::uint32_t {
    std::uint32_t count{};
    for (auto const type : EnumTraits<EntityType>::values) {
        count += lookups.for_type(type).row_count();
    }
    return count;
}

auto SpatialQueryManager::collect_hostile_entities_in_range(EntityLookupTables const& lookups,
                                                            Vector3d const origin,
                                                            Team const team,
                                                            double const radius,
                                                            std::span<EntityId> const out_entities,
                                                            std::span<std::uint32_t> const visited,
                                                            std::uint32_t const generation) const
    -> std::uint32_t {
    assert(generation != 0 && radius >= 0.);
    assert(visited.size() >= range_query_capacity(lookups));
    assert(out_entities.size() >= range_query_capacity(lookups));
    auto const& grid{collision_system_.uniform_grid_};
    auto const elapsed{grid.measure_range()};
    validate_grid_for_range_query(grid, Vector3f{origin}, static_cast<float>(radius));
    EntityTypeSizes offsets;
    std::uint32_t total_count{};
    for (auto const type : EnumTraits<EntityType>::values) {
        offsets[type] = total_count;
        total_count += lookups.for_type(type).row_count();
    }

    auto const hostile{hostile_filter(relationships_, team)};
    return collect_range(
        grid,
        lookups,
        tables_->locations,
        origin,
        radius,
        radius + pivot_query_padding_,
        out_entities,
        [&](EntityId id, EntityInstanceHandle handle) {
            if (!hostile(id, handle)) {
                return false;
            }

            auto& stamp{visited[offsets[id.entity_type()] + handle.index()]};
            if (stamp == generation) {
                return false;
            }
            stamp = generation;
            return true;
        },
        [](EntityId, std::uint32_t) { return true; });
}

auto SpatialQueryManager::collect_non_team_entities_in_range(
    EntityLookupTables const& lookups,
    Vector3f const& origin,
    Team const team,
    float const radius,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_non_team_entities_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    auto const& grid{collision_system_.uniform_grid_};
    auto const elapsed{grid.measure_range()};
    validate_grid_for_range_query(grid, origin, radius);
    {
        SANDBOX_PROFILE_SCOPE(
            "Sandbox::SpatialQueryManager::collect_non_team_entities_in_range::loop");
        return collect_entities_in_range(grid,
                                         lookups,
                                         tables_->locations,
                                         origin,
                                         radius,
                                         out_entities,
                                         hostile_filter(relationships_, team));
    }
}

auto SpatialQueryManager::collect_entities_of_type_in_range(
    EntityLookupTables const& lookups,
    Vector3f const& origin,
    EntityType const entity_type,
    float const radius,
    EntityId const ignored_entity,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_entities_of_type_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    auto const& grid{collision_system_.uniform_grid_};
    auto const elapsed{grid.measure_range()};
    validate_grid_for_range_query(grid, origin, radius);
    return collect_entities_in_range(
        grid,
        lookups,
        tables_->locations,
        origin,
        radius,
        out_entities,
        [entity_type, ignored_entity](EntityId const id, EntityInstanceHandle) {
            return id != ignored_entity && id.entity_type() == entity_type;
        });
}

void SpatialQueryManager::are_spheres_in_bounds(
    vectors3f::ConstView const centres,
    float const radius,
    std::span<collision::SphereInBoundsResult> const out_results) const {
    collision_system_.uniform_grid_.are_spheres_in_bounds(centres, radius, out_results);
}

auto SpatialQueryManager::entity_radius(EntityId const id) const noexcept -> float {
    auto const type{id.entity_type()};
    if (type != EntityType::PowerNode) {
        return entity_type_radius(type);
    }

    auto const& grid{collision_system_.uniform_grid_};
    auto const bounds_row{grid.entity_aabb_row(id)};
    if (bounds_row == collision::invalid_entity_aabb_row) {
        // A newly assigned target can precede publication of its mode-specific hull.
        return entity_type_radius(type);
    }
    auto const boxes{grid.entity_world_bounds()};
    auto const size{boxes.view_max_points().resolve()[bounds_row] -
                    boxes.view_min_points().resolve()[bounds_row]};
    return .5f * std::max({size.x(), size.y(), size.z()});
}

auto SpatialQueryManager::entity_type_radius(EntityType const entity_type) const noexcept -> float {
    return entity_radii_[entity_type];
}

auto SpatialQueryManager::entity_type_radii() const noexcept -> EntityTypeRadii const& {
    return entity_radii_;
}

void SpatialQueryManager::copy_entity_locations(EntityLookupTables const& lookups,
                                                std::span<EntityId const> const ids,
                                                vectors3f::View const output,
                                                FrameMemoryResource* const scratch_resource) const {
    auto const count{output.num()};
    assert(ids.size() == count);
    FrameArray<std::uint32_t> order{scratch_resource};
    FrameArray<EntityInstanceHandle> handles{scratch_resource};
    order.set_num(count);
    handles.set_num(count);
    auto const runs{lookups.lookup_handles(ids, order, handles)};
    for (std::uint32_t row{}; row < count; ++row) {
        output.set(row, {});
    }
    for (std::uint32_t run{}; run < runs.num; ++run) {
        // Bind locations once for each populated entity-type run.
        auto const locations{tables_->locations.const_view(runs.types[run])};
        auto const end{runs.end(run)};
        for (auto index{runs.offsets[run]}; index < end; ++index) {
            auto const row{order[index]};
            if (handles[row].is_valid()) {
                output.set(row, locations[ids[row]]);
            }
        }
    }
}
void SpatialQueryManager::copy_entity_motion(EntityLookupTables const& lookups,
                                             std::span<EntityId const> const ids,
                                             vectors3f::View const output_locations,
                                             vectors3f::View const output_velocities,
                                             std::span<EntityInstanceHandle> const handles,
                                             FrameMemoryResource* const scratch_resource) const {
    auto const count{output_locations.num()};
    assert(ids.size() == count && output_velocities.num() == count);
    FrameArray<std::uint32_t> order{scratch_resource};
    order.set_num(count);
    auto const runs{lookups.lookup_handles(ids, order, handles)};
    for (std::uint32_t row{}; row < count; ++row) {
        output_locations.set(row, {});
        output_velocities.set(row, {});
    }
    for (std::uint32_t run{}; run < runs.num; ++run) {
        // Bind motion once for each populated entity-type run.
        auto const locations{tables_->locations.const_view(runs.types[run])};
        auto const moving{VelocityTable::is_supported_type(runs.types[run])};
        auto const velocities{moving ? tables_->velocities.const_view(runs.types[run])
                                     : VelocityTable::const_view_type{}};
        auto const end{runs.end(run)};
        for (auto index{runs.offsets[run]}; index < end; ++index) {
            auto const row{order[index]};
            auto const handle{handles[row]};
            if (handle.is_valid()) {
                output_locations.set(row, locations[ids[row]]);
                if (moving) {
                    output_velocities.set(row, velocities[ids[row]]);
                }
            }
        }
    }
}

/* **************************************** */
// Collision and spatial-index lifecycle
/* **************************************** */
void SpatialQueryManager::set_static_collision(collision::WorldAABBs bounds,
                                               std::pmr::memory_resource& scratch) {
    collision_system_.set_static_collision(std::move(bounds), scratch);
}
void SpatialQueryManager::refresh_spatial_index(LevelReadAccess const& level) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::refresh_spatial_index");
    bind_motion(level.entity_tables());
    collision_system_.refresh_spatial_index(level);
}
void SpatialQueryManager::bind_motion(EntityTables const& tables) {
    tables_ = &tables;
}
void SpatialQueryManager::detect_overlaps(EntityLookupTables const& lookups,
                                          std::span<EntityId const> const overlap_candidates,
                                          collision::EntityEntityOverlaps& entity_overlaps,
                                          collision::EntityStaticOverlaps& static_overlaps,
                                          FrameMemoryResource* const scratch_resource) {
    collision_system_.detect_overlaps(
        lookups, overlap_candidates, entity_overlaps, static_overlaps, scratch_resource);
}
auto SpatialQueryManager::entity_collision_bounds() const
    -> collision::EntityCellData::CompactConstView {
    return collision_system_.entity_collision_bounds();
}
void SpatialQueryManager::collect_hull_candidates(WorldAABB bounds,
                                                  std::pmr::vector<std::uint32_t>& rows) const {
    rows.clear();
    auto const& grid{collision_system_.uniform_grid_};
    auto [lo, hi]{grid.to_cell_coord_bounds(bounds.min, bounds.max)};
    lo = component_max(lo, collision::CellCoord{});
    hi = component_min(hi, grid.max_grid_coord());
    if (lo.x() > hi.x() || lo.y() > hi.y() || lo.z() > hi.z()) {
        return;
    }

    collision::visit_populated_cells<0, 2>(
        lo,
        hi,
        grid.spec().chunk_side,
        [&](collision::CellCoord chunk) { return grid.has_dynamic_chunk(chunk); },
        [&](collision::CellCoord cell) {
            for (auto id : grid.cell_entities(cell)) {
                if (tables_->lookups.has_live_handle(id)) {
                    rows.push_back(grid.entity_aabb_row(id));
                }
            }
            return true;
        });
    std::ranges::sort(rows);
    auto const duplicates{std::ranges::unique(rows)};
    rows.erase(duplicates.begin(), duplicates.end());
}

auto SpatialQueryManager::static_collision_bounds() const
    -> collision::WorldAABBs::CompactConstView {
    return collision_system_.static_collision_bounds();
}

}
