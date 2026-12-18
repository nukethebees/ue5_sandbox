#include "ioj/sim/collision/spatial_query_manager.h"

#include <ioj/column_math.h>
#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/collision/collision_types.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/turrets/sim.h>
#include <ioj/soa_permutation.h>
#include <ioj/world_aabb.h>

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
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
}

namespace ioj::sim {
namespace {
template <typename IncludeEntity>
auto collect_entities_in_range(collision::CollisionUniformGrid const& grid,
                               EntityTables const& tables,
                               PlayerSpatialData const& player,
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
                for (auto const id : grid.cell_entities({x, y, z})) {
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
} // namespace

/* **************************************** */
// Construction and setup
/* **************************************** */
SpatialQueryManager::SpatialQueryManager(collision::ValidCollisionGridSpec const spec,
                                         collision::EntityAABBs const& entity_bounds,
                                         std::pmr::memory_resource& memory)
    : uniform_grid_{spec, memory}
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

    trace_impl<QueryMode::HitEntity>(uniform_grid_,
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

    trace_impl<QueryMode::TargetLineOfSight>(uniform_grid_,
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
    trace_impl<QueryMode::ClearLine>(uniform_grid_,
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
    uniform_grid_.trace_aabbs(traces, out_hits, ignored_entities, tables, player_id);
}

void SpatialQueryManager::sweep_closest_aabbs(
    vectors3f::ConstView const start_locations,
    vectors3f::ConstView const end_locations,
    Vector3f const moving_half_extent,
    TraceHits::CompactView const out_hits,
    std::span<EntityId const> const ignored_entities,
    collision::TraceEntityFilter const entity_filter) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::sweep_closest_aabbs");

    uniform_grid_.sweep_aabbs(LineTraceBatch{start_locations, end_locations},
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
    PlayerSpatialData const& player,
    Vector3f const& origin,
    Team const team,
    float const radius,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_non_team_entities_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    auto const& grid{uniform_grid_};
    auto const teams{tables.teams()};
    {
        SANDBOX_PROFILE_SCOPE(
            "Sandbox::SpatialQueryManager::collect_non_team_entities_in_range::loop");
        return collect_entities_in_range(
            grid, tables, player, origin, radius, out_entities, [&](EntityId id) {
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

    auto const& grid{uniform_grid_};
    return collect_entities_in_range(grid,
                                     tables,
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
    uniform_grid_.are_spheres_in_bounds(centres, radius, out_results);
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
    uniform_grid_.set_static_aabbs(std::move(bounds), scratch);
}
void SpatialQueryManager::refresh_spatial_index(LevelReadAccess const& level) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::refresh_spatial_index");
    auto const& tables{level.entity_tables()};
    using enum EntityType;
    std::array const batches{
        collision::collision_batch(tables, Mine),
        collision::collision_batch(tables, Missile),
        collision::collision_batch(tables, CapitalShip),
        collision::collision_batch(tables, Turret),
        collision::collision_batch(tables, Fighter),
    };
    uniform_grid_.rebuild_entity_grid(entity_aabbs_,
                                      {tables, level.player_spatial_data(), batches});
}
void SpatialQueryManager::detect_overlaps(EntityTables const& lookups,
                                          std::span<EntityId const> const overlap_candidates,
                                          collision::EntityEntityOverlaps& entity_overlaps,
                                          collision::EntityStaticOverlaps& static_overlaps,
                                          FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::detect_overlaps");

    if (overlap_candidates.empty()) {
        entity_overlaps.reset();
        static_overlaps.reset();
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
    auto const valid_count{
        uniform_grid_.gather_bounds(lookups, EntityRuns{sorted}, sorted, bounds)};

    // Count first so each candidate can write into a disjoint output span without allocating.
    FrameArray<collision::CollisionUniformGrid::OverlapCounts> counts{scratch_resource};
    FrameArray<collision::CollisionUniformGrid::OverlapCounts> offsets{scratch_resource};
    counts.set_num(valid_count);
    offsets.set_num(valid_count);
    constexpr std::uint32_t grain_size{64};
    auto const range{oneapi::tbb::blocked_range<std::uint32_t>{0, valid_count, grain_size}};
    {
        SANDBOX_PROFILE_SCOPE("overlap_count");
        oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
            SANDBOX_PROFILE_SCOPE("overlap_count_chunk");
            auto const end{chunk.end()};
            for (auto index{chunk.begin()}; index < end; ++index) {
                auto const id{sorted[index]};
                counts[index] = uniform_grid_.count_overlaps(bounds[index], id);
            }
        });
    }

    {
        SANDBOX_PROFILE_SCOPE("overlap_output_setup");
        std::uint64_t entity_total{};
        std::uint64_t static_total{};
        for (std::uint32_t index{}; index < valid_count; ++index) {
            offsets[index] = {static_cast<collision::OverlapEntryCount>(entity_total),
                              static_cast<collision::OverlapEntryCount>(static_total)};
            entity_total += counts[index].entities;
            static_total += counts[index].static_geometry;
            assert(std::in_range<std::int32_t>(entity_total));
            assert(std::in_range<std::int32_t>(static_total));
        }
        entity_overlaps.set_num(static_cast<collision::OverlapEntryCount>(entity_total));
        static_overlaps.set_num(static_cast<collision::OverlapEntryCount>(static_total));
    }

    auto const entity_output{entity_overlaps.view()};
    auto const static_output{static_overlaps.view()};
    auto const first_entity_output{entity_output.first_entities()};
    auto const second_entity_output{entity_output.second_entities()};
    auto const static_entity_output{static_output.entities()};
    auto const static_index_output{static_output.static_geometry_indices()};
    {
        SANDBOX_PROFILE_SCOPE("overlap_fill");
        oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
            SANDBOX_PROFILE_SCOPE("overlap_fill_chunk");
            auto const end{chunk.end()};
            for (auto index{chunk.begin()}; index < end; ++index) {
                auto const count{counts[index]};
                if (count.entities == 0 && count.static_geometry == 0) {
                    continue;
                }
                auto const id{sorted[index]};
                auto const offset{offsets[index]};
                auto const first_entities{
                    first_entity_output.subspan(offset.entities, count.entities)};
                auto const second_entities{
                    second_entity_output.subspan(offset.entities, count.entities)};
                auto const static_entities{
                    static_entity_output.subspan(offset.static_geometry, count.static_geometry)};
                auto const static_indices{
                    static_index_output.subspan(offset.static_geometry, count.static_geometry)};

                uniform_grid_.write_overlaps(bounds[index], id, first_entities, static_indices);
                for (collision::OverlapEntryCount pair{}; pair < count.entities; ++pair) {
                    auto const other{first_entities[pair]};
                    first_entities[pair] = std::min(id, other);
                    second_entities[pair] = std::max(id, other);
                }
                std::ranges::fill(static_entities, id);
            }
        });
    }

    finalize_overlaps(entity_overlaps, static_overlaps, scratch_resource);
}
void SpatialQueryManager::finalize_overlaps(collision::EntityEntityOverlaps& entity_overlaps,
                                            collision::EntityStaticOverlaps& static_overlaps,
                                            FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::finalize_overlaps");
    auto const entity_overlap_count{entity_overlaps.num()};
    auto const static_overlap_count{static_overlaps.num()};
    auto const sort_index_count{std::max(entity_overlap_count, static_overlap_count)};
    FrameArray<std::int32_t> sort_indices{scratch_resource};
    sort_indices.reserve(sort_index_count);

    auto const entity_columns{entity_overlaps.view()};
    auto const static_columns{static_overlaps.view()};
    auto const first_entities{entity_columns.first_entities()};
    auto const second_entities{entity_columns.second_entities()};
    auto const static_entities{static_columns.entities()};
    auto const static_indices{static_columns.static_geometry_indices()};

    if (entity_overlap_count > 1) {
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

    if (static_overlap_count > 1) {
        sort_indices.set_num(static_overlap_count);
        auto const indices{sort_indices.view()};
        std::iota(indices.begin(), indices.end(), 0);
        std::ranges::sort(indices, [&](std::int32_t const lhs, std::int32_t const rhs) {
            auto const lhs_entity{static_entities[lhs]};
            auto const rhs_entity{static_entities[rhs]};
            return lhs_entity < rhs_entity ||
                   (lhs_entity == rhs_entity && static_indices[lhs] < static_indices[rhs]);
        });
        apply_permutation(static_entities, indices);
        apply_permutation(static_indices, indices);

        collision::OverlapEntryCount write_index{1};
        for (collision::OverlapEntryCount read_index{1}; read_index < static_overlap_count;
             ++read_index) {
            if (static_entities[read_index] == static_entities[write_index - 1] &&
                static_indices[read_index] == static_indices[write_index - 1]) {
                continue;
            }
            static_overlaps.copy_element(write_index, static_columns, read_index);
            ++write_index;
        }
        static_overlaps.set_num(write_index);
    }
}
auto SpatialQueryManager::entity_collision_bounds() const
    -> collision::EntityCellData::CompactConstView {
    return uniform_grid_.entity_world_bounds();
}
auto SpatialQueryManager::static_collision_bounds() const
    -> collision::WorldAABBs::CompactConstView {
    return uniform_grid_.static_aabbs().const_view();
}

}
