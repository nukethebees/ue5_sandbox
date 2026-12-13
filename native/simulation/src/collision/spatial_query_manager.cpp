#include "ioj/sim/collision/spatial_query_manager.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/turrets/sim.h>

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

    if (request.ignored_entities.empty()) {
        uniform_grid.trace_aabbs(trace_view, hits);
    } else {
        uniform_grid.trace_aabbs(trace_view, hits, request.ignored_entities);
    }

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
template <typename IncludeEntity>
auto collect_entities_in_range(collision::CollisionUniformGrid const& grid,
                               EntityLookupTables const& lookups,
                               EnumArray<vectors3f::ConstView, EntityType> const& locations,
                               Vector3f const origin,
                               float const radius,
                               std::span<EntityId> const out_entities,
                               IncludeEntity&& include_entity) -> std::uint32_t {
    if (out_entities.empty()) {
        return 0;
    }

    auto const absolute_radius{std::abs(radius)};
    auto const radius_extent{Vector3f{absolute_radius, absolute_radius, absolute_radius}};
    auto [min_coord,
          max_coord]{grid.to_cell_coord_bounds(origin - radius_extent, origin + radius_extent)};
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
    for (auto const type : EnumTraits<EntityType>::values) {
        // Bind each type's table once before scanning.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        handles[type] = lookups.for_type(type).entries();
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    }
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
                for (auto const id : grid.cell_entities({x, y, z})) {
                    // Select the candidate type's already-bound lookup span.
                    auto const handle{handles[id.entity_type()][id.index()]};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
                    if (!handle.is_valid() || !include_entity(id)) {
                        continue;
                    }
                    auto const local_index{handle.index()};

                    auto const written_end{first + count};
                    if (std::find(first, written_end, id) != written_end) {
                        continue;
                    }

                    // Select the candidate type's already-bound location view.
                    if (size_squared(locations[id.entity_type()][local_index] - origin) <=
                        radius_squared) {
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
} // namespace

/* **************************************** */
// Construction and setup
/* **************************************** */
void SpatialQueryManager::initialise(collision::CollisionGridSpec const grid_spec,
                                     collision::EntityAABBs const& entity_bounds) {
    collision_system_.initialise(grid_spec, entity_bounds);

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

    trace_impl<QueryMode::HitEntity>(collision_system_.uniform_grid_,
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

    trace_impl<QueryMode::TargetLineOfSight>(collision_system_.uniform_grid_,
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
    trace_impl<QueryMode::ClearLine>(collision_system_.uniform_grid_,
                                     scratch_resource,
                                     {.start_locations = start_locations,
                                      .end_locations = end_locations,
                                      .ignored_entities = ignored_entities,
                                      .out_flags = clear_lines});
}

void SpatialQueryManager::trace_closest_lines(
    EntityLookupTables const* const lookups,
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_closest_lines");

    LineTraceBatch const traces{start_locations, end_locations};
    collision_system_.uniform_grid_.trace_aabbs(traces, out_hits, ignored_entities, lookups);
}

void SpatialQueryManager::sweep_closest_aabbs(
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    Vector3f const moving_half_extent,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities,
    collision::TraceEntityFilter const entity_filter) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::sweep_closest_aabbs");

    collision_system_.uniform_grid_.sweep_aabbs(LineTraceBatch{start_locations, end_locations},
                                                moving_half_extent,
                                                out_hits,
                                                ignored_entities,
                                                entity_filter);
}

/* **************************************** */
// Scalar and entity queries
/* **************************************** */
auto SpatialQueryManager::collect_non_team_entities_in_range(
    EntityTables const& tables,
    Vector3f const& origin,
    Team const team,
    float const radius,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_non_team_entities_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    auto const& grid{collision_system_.uniform_grid_};
    validate_grid_for_range_query(grid, origin, radius);
    {
        SANDBOX_PROFILE_SCOPE(
            "Sandbox::SpatialQueryManager::collect_non_team_entities_in_range::loop");
        auto const teams{tables.team_columns()};
        return collect_entities_in_range(grid,
                                         tables.lookups,
                                         locations_,
                                         origin,
                                         radius,
                                         out_entities,
                                         [team, &teams](EntityId id) {
                                             return teams[id.entity_type()].empty() ||
                                                    teams[id.entity_type()][id.index()] != team;
                                         });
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
    validate_grid_for_range_query(grid, origin, radius);
    return collect_entities_in_range(grid,
                                     lookups,
                                     locations_,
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
    collision_system_.uniform_grid_.are_spheres_in_bounds(centres, radius, out_results);
}

auto SpatialQueryManager::entity_type_radius(EntityType const entity_type) const noexcept -> float {
    return entity_radii_[entity_type];
}

auto SpatialQueryManager::entity_type_radii() const noexcept -> EntityTypeRadii const& {
    return entity_radii_;
}

void SpatialQueryManager::copy_entity_locations(EntityTables const& tables,
                                                std::span<EntityId const> const ids,
                                                vectors3f::View const output,
                                                FrameMemoryResource* const scratch_resource) const {
    auto const count{output.num()};
    assert(ids.size() == count);
    FrameArray<EntityInstanceHandle> handles{scratch_resource};
    handles.set_num(count);
    copy_entity_motion(tables, ids, output, {}, handles, scratch_resource);
}
void SpatialQueryManager::copy_entity_motion(EntityTables const& tables,
                                             std::span<EntityId const> const ids,
                                             vectors3f::View const output_locations,
                                             vectors3f::View const output_velocities,
                                             std::span<EntityInstanceHandle> const handles,
                                             FrameMemoryResource* const scratch_resource) const {
    auto const count{output_locations.num()};
    assert(ids.size() == count &&
           (output_velocities.is_empty() || output_velocities.num() == count));
    FrameArray<std::uint32_t> order{scratch_resource};
    order.set_num(count);
    auto const runs{tables.lookups.lookup_handles(ids, order, handles)};
    auto const& shared{tables.shared};
    auto const motion{shared.motion.const_view()};
    auto const positions{motion.view_locations().resolve()};
    auto const velocities{motion.view_velocities().resolve()};
    auto const stationary{shared.stationary.const_view().view_locations().resolve()};
    bool const with_velocity{!output_velocities.is_empty()};
    for (std::uint32_t row{}; row < count; ++row) {
        output_locations.set(row, {});
        if (with_velocity) {
            output_velocities.set(row, {});
        }
    }

    for (std::uint32_t run{}; run < runs.num; ++run) {
        auto const end{runs.end(run)};
        auto const gather{[&](auto read) {
            for (auto index{runs.offsets[run]}; index < end; ++index) {
                auto const row{order[index]};
                if (handles[row].is_valid()) {
                    read(row, ids[row].index());
                }
            }
        }};
        auto const moving{[&](auto const& table) {
            auto const lookup{table.const_view().motion()};
            gather([&](auto row, auto slot) {
                auto const source{lookup[slot].index()};
                output_locations.set(row, positions[source]);
                if (with_velocity) {
                    output_velocities.set(row, velocities[source]);
                }
            });
        }};
        auto const fixed{[&](auto const& table) {
            auto const lookup{table.const_view().stationary()};
            gather([&](auto row, auto slot) {
                output_locations.set(row, stationary[lookup[slot].index()]);
            });
        }};
        switch (runs.types[run]) {
            case EntityType::Fighter:
                moving(shared.fighter_lookup);
                break;
            case EntityType::Missile:
                moving(shared.missile_lookup);
                break;
            case EntityType::CapitalShip:
                fixed(shared.capital_ship_lookup);
                break;
            case EntityType::Turret:
                fixed(shared.turret_lookup);
                break;
            case EntityType::Mine:
                fixed(shared.mine_lookup);
                break;
            case EntityType::PlayerShip:
                gather([&](auto row, auto) {
                    output_locations.set(row, locations_[EntityType::PlayerShip][0]);
                    if (with_velocity) {
                        output_velocities.set(row, velocities_[EntityType::PlayerShip][0]);
                    }
                });
                break;
            default:
                std::unreachable();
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
    bind_motion(level);
    collision_system_.refresh_spatial_index(level);
}
void SpatialQueryManager::bind_motion(LevelReadAccess const& level) {
    locations_ = {};
    velocities_ = {};
    locations_[EntityType::CapitalShip] =
        level.capitals().get_entities().view_locations().resolve();
    locations_[EntityType::Fighter] = level.fighters().entities().view_locations().resolve();
    locations_[EntityType::Turret] = level.turrets().get_entities().view_locations().resolve();
    locations_[EntityType::Missile] = level.missiles().view_locations().resolve();
    velocities_[EntityType::Missile] = level.missiles().view_velocities().resolve();
    locations_[EntityType::Mine] = level.mines().view_locations().resolve();
    velocities_[EntityType::Fighter] = level.fighters().entities().view_velocities().resolve();
    if (auto const* player{level.player()}) {
        auto const& physical{player->physical_state()};
        set_player_motion(Vector3f{physical.transform.location}, Vector3f{physical.velocity});
    }
}
void SpatialQueryManager::set_player_motion(Vector3f location, Vector3f velocity) {
    player_location_ = location;
    player_velocity_ = velocity;
    locations_[EntityType::PlayerShip] = {
        {&player_location_.x(), 1}, {&player_location_.y(), 1}, {&player_location_.z(), 1}};
    velocities_[EntityType::PlayerShip] = {
        {&player_velocity_.x(), 1}, {&player_velocity_.y(), 1}, {&player_velocity_.z(), 1}};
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
auto SpatialQueryManager::static_collision_bounds() const
    -> collision::WorldAABBs::CompactConstView {
    return collision_system_.static_collision_bounds();
}

}
