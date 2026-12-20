#include "ioj/sim/collision/spatial_query_manager.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/sim/collision/collision_data.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>
#include <ioj/vector_value_math.h>
#include <ioj/vectors3f.h>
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
#include <utility>

namespace ioj::sim::collision {
namespace {
/* **************************************** */
// Internal helpers
/* **************************************** */
constexpr std::size_t axis_count{3};
constexpr float no_trace_hit{std::numeric_limits<float>::infinity()};

auto to_cell(float const value, float const cell_dimension, float const half_grid_extent) noexcept
    -> int {
    return static_cast<int>(std::floor((value + half_grid_extent) / cell_dimension));
}
auto to_closed_max_cell(float const value,
                        float const cell_dimension,
                        int const grid_dimension,
                        float const half_grid_extent) noexcept -> int {
    if (value == half_grid_extent) {
        return grid_dimension - 1;
    }
    return to_cell(value, cell_dimension, half_grid_extent);
}

/* **************************************** */
// Grid spec
/* **************************************** */
auto num_cells(CollisionGridSpec const spec) noexcept -> GridCellCount {
    return GridCellCount{spec.dimensions.product<GridCellCount::value_type>()};
}
auto to_index(CollisionGridSpec const spec, CellCoord const coordinate) noexcept -> CellIndex {
    return CellIndex{static_cast<CellIndex::value_type>(
        coordinate.x() + coordinate.y() * spec.dimensions.x() +
        coordinate.z() * spec.dimensions.x() * spec.dimensions.y())};
}
auto to_max_cell_coord(CollisionGridSpec const spec, Vector3f const position) noexcept
    -> CellCoord {
    auto const half_size{grid_half_size(spec)};
    CellCoord result;
    for (std::size_t axis{}; axis < axis_count; ++axis) {
        result[axis] = to_closed_max_cell(
            position[axis], spec.cell_dimensions[axis], spec.dimensions[axis], half_size[axis]);
    }
    return result;
}
auto to_cell_min(CollisionGridSpec const spec, CellCoord const coordinate) noexcept -> Vector3f {
    return Vector3f{coordinate} * spec.cell_dimensions - grid_half_size(spec);
}

/* **************************************** */
// Bounds queries
/* **************************************** */
auto is_cell_coord_in_bounds(CollisionGridSpec const spec, CellCoord const coordinate) noexcept
    -> bool {
    return coordinate.x() >= 0 && coordinate.x() < spec.dimensions.x() && coordinate.y() >= 0 &&
           coordinate.y() < spec.dimensions.y() && coordinate.z() >= 0 &&
           coordinate.z() < spec.dimensions.z();
}
void are_spheres_in_bounds(CollisionGridSpec const spec,
                           vectors3f::ConstView const centres,
                           float const radius,
                           std::span<SphereInBoundsResult> const results) noexcept {
    assert(static_cast<std::size_t>(centres.num()) == results.size());
    assert(std::isfinite(radius));
    assert(radius >= 0.0f);

    auto const half_size{grid_half_size(spec)};
    auto const min_x{-half_size.x() + radius};
    auto const min_y{-half_size.y() + radius};
    auto const min_z{-half_size.z() + radius};
    auto const max_x{half_size.x() - radius};
    auto const max_y{half_size.y() - radius};
    auto const max_z{half_size.z() - radius};

    auto const count{static_cast<std::size_t>(centres.num())};
    auto const xs{centres.xs()};
    auto const ys{centres.ys()};
    auto const zs{centres.zs()};
    for (std::size_t index{}; index < count; ++index) {
        auto const is_in_bounds{xs[index] >= min_x && xs[index] <= max_x && ys[index] >= min_y &&
                                ys[index] <= max_y && zs[index] >= min_z && zs[index] <= max_z};
        results[index] = static_cast<SphereInBoundsResult>(is_in_bounds);
    }
}

/* **************************************** */
// AABB tracing
/* **************************************** */
auto trace_aabb(Vector3f const trace_start,
                Vector3f const inverse_trace_delta,
                Vector3f const trace_delta,
                Vector3f const aabb_min,
                Vector3f const aabb_max) noexcept -> float {
    float minimum_t{};
    float maximum_t{1.0f};

    for (std::size_t axis{}; axis < axis_count; ++axis) {
        auto const slab_min{aabb_min[axis]};
        auto const slab_max{aabb_max[axis]};
        auto const start{trace_start[axis]};
        auto const axis_delta{trace_delta[axis]};
        if (axis_delta == 0.0f) {
            if (start < slab_min || start > slab_max) {
                return no_trace_hit;
            }
            continue;
        }

        auto first_t{(slab_min - start) * inverse_trace_delta[axis]};
        auto second_t{(slab_max - start) * inverse_trace_delta[axis]};
        if (first_t > second_t) {
            std::swap(first_t, second_t);
        }
        minimum_t = std::max(minimum_t, first_t);
        maximum_t = std::min(maximum_t, second_t);
        if (minimum_t > maximum_t) {
            return no_trace_hit;
        }
    }
    return minimum_t;
}

auto sweep_aabb(Vector3f const trace_start,
                Vector3f const inverse_trace_delta,
                Vector3f const trace_delta,
                Vector3f const aabb_min,
                Vector3f const aabb_max,
                Vector3f const moving_half_extent) noexcept -> float {
    return trace_aabb(trace_start,
                      inverse_trace_delta,
                      trace_delta,
                      aabb_min - moving_half_extent,
                      aabb_max + moving_half_extent);
}

/* **************************************** */
// Grid traversal
/* **************************************** */
class GridTraversal {
  public:
    GridTraversal() noexcept = default;
    [[nodiscard]] static auto create(ValidCollisionGridSpec spec,
                                     Vector3f start,
                                     Vector3f end,
                                     GridTraversal& result) noexcept -> bool;
    [[nodiscard]] auto current_cell() const noexcept -> CellCoord;
    [[nodiscard]] auto advance() noexcept -> bool;
  private:
    static constexpr float no_axis_crossing_t{std::numeric_limits<float>::infinity()};

    CellCoord current_cell_;
    CellCoord dimensions_;
    CellCoord steps_;
    Vector3f next_t_;
    Vector3f t_deltas_;
};

auto GridTraversal::create(ValidCollisionGridSpec const grid,
                           Vector3f const start,
                           Vector3f const end,
                           GridTraversal& result) noexcept -> bool {
    auto const spec{grid.get()};
    if (!is_position_in_bounds(grid_half_size(spec), start)) {
        return false;
    }

    result.dimensions_ = spec.dimensions;
    result.current_cell_ = component_min(to_cell_coord(spec, start), spec.dimensions - 1);
    auto const delta{end - start};
    auto const cell_min{to_cell_min(spec, result.current_cell_)};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (delta[axis] == 0.0f) {
            result.steps_[axis] = 0;
            result.next_t_[axis] = no_axis_crossing_t;
            result.t_deltas_[axis] = no_axis_crossing_t;
            continue;
        }

        result.steps_[axis] = delta[axis] > 0.0f ? 1 : -1;
        auto const next_boundary{cell_min[axis] +
                                 (result.steps_[axis] > 0 ? spec.cell_dimensions[axis] : 0.0f)};
        result.next_t_[axis] = (next_boundary - start[axis]) / delta[axis];
        result.t_deltas_[axis] = spec.cell_dimensions[axis] / std::abs(delta[axis]);
    }
    return true;
}
auto GridTraversal::current_cell() const noexcept -> CellCoord {
    return current_cell_;
}
auto GridTraversal::advance() noexcept -> bool {
    auto const next_t{std::min({next_t_.x(), next_t_.y(), next_t_.z()})};
    if (next_t > 1.0f) {
        return false;
    }
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (next_t_[axis] == next_t) {
            current_cell_[axis] += steps_[axis];
            if (current_cell_[axis] < 0 || current_cell_[axis] >= dimensions_[axis]) {
                return false;
            }
            next_t_[axis] += t_deltas_[axis];
        }
    }
    return true;
}
}

/* **************************************** */
// Coordinate conversion
/* **************************************** */
auto to_cell_coord(float const value, float const cell_dimension, int const grid_dimension) noexcept
    -> int {
    auto const half_extent{static_cast<float>(grid_dimension) * cell_dimension * 0.5f};
    return to_cell(value, cell_dimension, half_extent);
}
auto to_cell_coord(CollisionGridSpec const spec, Vector3f const position) noexcept -> CellCoord {
    auto const half_size{grid_half_size(spec)};
    CellCoord result;
    for (std::size_t axis{}; axis < axis_count; ++axis) {
        result[axis] = to_cell(position[axis], spec.cell_dimensions[axis], half_size[axis]);
    }
    return result;
}
auto to_cell_coord_bounds(CollisionGridSpec const spec,
                          Vector3f const min_point,
                          Vector3f const max_point) noexcept -> CellCoordBounds {
    return {to_cell_coord(spec, min_point), to_max_cell_coord(spec, max_point)};
}
auto to_cell_min(int const coordinate,
                 float const cell_dimension,
                 int const grid_dimension) noexcept -> float {
    auto const half_extent{static_cast<float>(grid_dimension) * cell_dimension * 0.5f};
    return static_cast<float>(coordinate) * cell_dimension - half_extent;
}

/* **************************************** */
// Entity world bounds
/* **************************************** */
auto make_entity_world_bounds(EntityAABBs const& bounds,
                              EntityType const type,
                              Vector3f const position,
                              Quaternion4f const orientation) noexcept -> WorldAabb {
    auto const centre{position + rotate_vector(orientation, bounds.centre(type))};
    auto const local_extent{bounds.half_extents(type)};
    auto const extent{abs(rotate_vector(orientation, Vector3f{local_extent.x(), 0.0f, 0.0f})) +
                      abs(rotate_vector(orientation, Vector3f{0.0f, local_extent.y(), 0.0f})) +
                      abs(rotate_vector(orientation, Vector3f{0.0f, 0.0f, local_extent.z()}))};
    return {centre - extent, centre + extent};
}

auto get_entity_radius(EntityAABBs const& bounds, EntityType const type) noexcept -> float {
    auto const half_extents{bounds.half_extents(type)};
    return std::max({half_extents.x(), half_extents.y(), half_extents.z()});
}
} // namespace ioj::sim::collision

namespace ioj::sim {

auto SpatialQueryManager::cell_entities(collision::CellCoord const cell_coord) const
    -> std::span<EntityId const> {
    assert(collision::is_cell_coord_in_bounds(spec_, cell_coord));
    auto const element{static_cast<std::size_t>(collision::to_index(spec_, cell_coord).value())};
    auto const count{dynamic_cell_counts_[element]};
    if (count == 0) {
        return {};
    }

    return std::span{dynamic_entities_}.subspan(
        static_cast<std::size_t>(dynamic_cell_offsets_[element]), count);
}

template <typename IncludeEntity>
auto SpatialQueryManager::collect_entities_in_range(EntityTables const& tables,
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
        locations[type] = tables.locations(type);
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
                    if (!contains_entity(rows, id) || !include_entity(id)) {
                        continue;
                    }

                    auto const written_end{first + count};
                    if (std::find(first, written_end, id) != written_end) {
                        continue;
                    }

                    auto const type{id.entity_type()};
                    auto const position{
                        locations[type][rows[entity_identity_offsets[type] + id.index()]]};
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
    , entity_aabbs_{entity_bounds}
    , dynamic_cell_offsets_{collision::num_cells(spec).value(), &memory}
    , dynamic_cell_counts_{collision::num_cells(spec).value(), &memory}
    , dynamic_non_empty_cell_indices_{&memory}
    , dynamic_entities_{&memory}
    , dynamic_aabbs_{memory}
    , entity_cell_data_{memory}
    , static_aabbs_{memory}
    , static_cell_offsets_{std::size_t{collision::num_cells(spec).value()} + 1, &memory}
    , static_aabb_indices_{&memory} {
    for (auto const type : EnumTraits<EntityType>::values) {
        entity_radii_[type] = collision::get_entity_radius(entity_bounds, type);
    }
}

/* **************************************** */
// Batched line queries
/* **************************************** */
void SpatialQueryManager::trace_closest_lines(EntityTables const* const tables,
                                              vectors3f::ConstView const start_locations,
                                              vectors3f::ConstView const end_locations,
                                              TraceHits::CompactView const out_hits) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_closest_lines");

    trace_aabbs_impl<TraceKind::Line>(start_locations, end_locations, out_hits, {}, tables);
}

void SpatialQueryManager::sweep_closest_aabbs(vectors3f::ConstView const start_locations,
                                              vectors3f::ConstView const end_locations,
                                              Vector3f const moving_half_extent,
                                              TraceHits::CompactView const out_hits) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::sweep_closest_aabbs");

    assert(is_nonnegative_finite(moving_half_extent));

    trace_aabbs_impl<TraceKind::Sweep>(
        start_locations, end_locations, out_hits, moving_half_extent, nullptr);
}

template <SpatialQueryManager::TraceKind Kind>
void SpatialQueryManager::trace_aabbs_impl(vectors3f::ConstView const start_locations,
                                           vectors3f::ConstView const end_locations,
                                           TraceHits::CompactView const hits,
                                           Vector3f const moving_half_extent,
                                           EntityTables const* const tables) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::trace_aabbs_impl");

    auto const trace_count{start_locations.num()};
    assert(trace_count == end_locations.num());
    hits.validate();
    assert(trace_count == hits.num());

    if (trace_count == 0) {
        return;
    }

    auto const spec{grid_spec()};
    auto const max_cell_coord{spec.dimensions - 1};
    auto const static_aabbs{static_aabbs_.const_view()};
    auto const entity_aabbs{dynamic_aabbs_.const_view()};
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

    for (std::uint32_t trace_index{}; trace_index < trace_count; ++trace_index) {
        hit_flags[trace_index] = TraceHit{};
        hit_entities[trace_index] = EntityId{};

        auto const start{start_locations[trace_index]};
        auto const end{end_locations[trace_index]};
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

        auto const trace_cell{[&](collision::CellIndex::value_type const cell_index) {
            auto const element{static_cast<std::size_t>(cell_index)};
            auto const count{dynamic_cell_counts_[element]};
            auto const entity_count{static_cast<std::uint32_t>(count)};
            if (entity_count > 0) {
                auto const entities{std::span{dynamic_entities_}.subspan(
                    static_cast<std::size_t>(dynamic_cell_offsets_[element]), count)};
                auto const aabb_offset{dynamic_cell_offsets_[element]};
                for (std::uint32_t entity_index{}; entity_index < entity_count; ++entity_index) {
                    auto const id{entities[entity_index]};
                    if (tables && !contains_entity(rows, id)) {
                        continue;
                    }
                    if constexpr (Kind == TraceKind::Sweep) {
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

            auto const static_indices{static_aabb_indices_for_cell(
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
        return collect_entities_in_range(tables, origin, radius, out_entities, [&](EntityId id) {
            return !is_team_agent(id.entity_type()) || teams[team_agent_index(id)] != team;
        });
    }
}

auto SpatialQueryManager::collect_entities_of_type_in_range(
    EntityTables const& tables,
    Vector3f const& origin,
    EntityType const entity_type,
    float const radius,
    EntityId const ignored_entity,
    std::span<EntityId> const out_entities) const -> std::uint32_t {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::collect_entities_of_type_in_range");

    if (out_entities.empty()) {
        return 0;
    }

    return collect_entities_in_range(
        tables, origin, radius, out_entities, [entity_type, ignored_entity](EntityId const id) {
            return id != ignored_entity && id.entity_type() == entity_type;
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
void SpatialQueryManager::set_static_collision(collision::WorldAabbs bounds,
                                               std::pmr::memory_resource& scratch) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::rebuild_static_grid");

    static_aabbs_ = std::move(bounds);
    std::ranges::fill(static_cell_offsets_, 0u);

    auto const spec{spec_.get()};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};

    auto const aabbs{static_aabbs_.const_view()};
    auto const aabb_count{aabbs.num()};
    auto const min_points{aabbs.min_points().resolve()};
    auto const max_points{aabbs.max_points().resolve()};

    // Count AABB/cell membership and validate covered bounds.
    for (std::uint32_t aabb_index{}; aabb_index < aabb_count; ++aabb_index) {
        auto const min_point{min_points[aabb_index]};
        auto const max_point{max_points[aabb_index]};
        auto const [min_cell,
                    max_cell]{collision::to_cell_coord_bounds(spec, min_point, max_point)};
        if (!collision::is_cell_coord_in_bounds(spec, min_cell) ||
            !collision::is_cell_coord_in_bounds(spec, max_cell)) {
            fatal_error("Static AABB maps outside the collision grid");
        }

        auto plane_index{min_cell.x() + min_cell.y() * row_stride + min_cell.z() * plane_stride};
        auto const max_x{max_cell.x()};
        auto const max_y{max_cell.y()};
        auto const max_z{max_cell.z()};
        for (auto z{min_cell.z()}; z <= max_z; ++z) {
            auto row_index{plane_index};
            for (auto y{min_cell.y()}; y <= max_y; ++y) {
                auto cell_index{row_index};
                for (auto x{min_cell.x()}; x <= max_x; ++x, ++cell_index) {
                    ++static_cell_offsets_[static_cast<std::size_t>(cell_index) + 1];
                }
                row_index += row_stride;
            }
            plane_index += plane_stride;
        }
    }

    std::uint64_t membership_count{};
    for (auto& offset : static_cell_offsets_) {
        membership_count += offset;
        assert(std::in_range<std::uint32_t>(membership_count));
        offset = static_cast<std::uint32_t>(membership_count);
    }

    static_aabb_indices_.resize(static_cell_offsets_.back());
    std::pmr::vector<std::uint32_t> write_indices{
        static_cell_offsets_.begin(), static_cell_offsets_.end() - 1, &scratch};
    for (std::uint32_t aabb_index{}; aabb_index < aabb_count; ++aabb_index) {
        assert(std::in_range<AabbIndex>(aabb_index));
        auto const packed_index{static_cast<AabbIndex>(aabb_index)};
        auto const min_point{min_points[aabb_index]};
        auto const max_point{max_points[aabb_index]};
        auto const [min_cell,
                    max_cell]{collision::to_cell_coord_bounds(spec, min_point, max_point)};
        auto plane_index{min_cell.x() + min_cell.y() * row_stride + min_cell.z() * plane_stride};
        auto const max_x{max_cell.x()};
        auto const max_y{max_cell.y()};
        auto const max_z{max_cell.z()};

        for (auto z{min_cell.z()}; z <= max_z; ++z) {
            auto row_index{plane_index};
            for (auto y{min_cell.y()}; y <= max_y; ++y) {
                auto cell_index{row_index};
                for (auto x{min_cell.x()}; x <= max_x; ++x, ++cell_index) {
                    auto& write_index{write_indices[static_cast<std::size_t>(cell_index)]};
                    static_aabb_indices_[write_index++] = packed_index;
                }
                row_index += row_stride;
            }
            plane_index += plane_stride;
        }
    }
}

auto SpatialQueryManager::static_aabb_indices_for_cell(
    collision::CellIndex const cell_index) const noexcept -> std::span<AabbIndex const> {
    auto const cell{static_cast<std::size_t>(cell_index.value())};
    auto const begin{static_cell_offsets_[cell]};
    return std::span{static_aabb_indices_}.subspan(begin, static_cell_offsets_[cell + 1] - begin);
}

void SpatialQueryManager::refresh_spatial_index(EntityTables const& tables) {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::refresh_spatial_index");
    using enum EntityType;
    constexpr std::array types{PlayerShip, Mine, Missile, CapitalShip, Turret, Fighter};

    {
        SANDBOX_PROFILE_SCOPE("SpatialQueryManager::begin_entity_grid");

        for (auto const encoded_cell_index : dynamic_non_empty_cell_indices_) {
            auto const cell_index{encoded_cell_index.value()};
            dynamic_cell_counts_[static_cast<std::size_t>(cell_index)] = 0;
        }

        dynamic_non_empty_cell_indices_.clear();
        entity_cell_data_.reset();
    }

    auto const healths{tables.healths()};
    std::uint64_t max_entity_count{};
    for (auto const type : types) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        max_entity_count += tables.ids(type).size();
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    }

    assert(max_entity_count <= collision::EntityCellData::max_capacity);
    entity_cell_data_.add_uninitialised(static_cast<std::uint32_t>(max_entity_count));
    auto const output{entity_cell_data_.view().resolve()};
    collision::EntityAabbRow output_row{};

    for (auto const type : types) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        auto const ids{tables.ids(type)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        auto const locations{tables.locations(type)};
        auto const orientations{is_turning(type) || is_fixed_orientation(type)
                                    ? tables.orientations(type)
                                    : quaternion4fs::ConstView{}};
        auto const count{ids.size()};
        assert(count == locations.num());
        for (std::uint32_t i{}; i < count; ++i) {
            auto const id{ids[i]};
            if (is_team_agent(type) && is_dead(healths[team_agent_index(id)])) {
                continue;
            }

            auto const orientation{orientations.is_empty() ? Quaternion4f{} : orientations[i]};
            write_entity_bounds(output,
                                output_row++,
                                id,
                                collision::make_entity_world_bounds(
                                    entity_aabbs_, type, locations[i], orientation));
        }
    }

    entity_cell_data_.set_num(output_row);

    auto const spec{grid_spec()};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};
    {
        SANDBOX_PROFILE_SCOPE("calculate entity cell offsets");

        CellEntryOffset entry_count{};
        for (auto const encoded_cell_index : dynamic_non_empty_cell_indices_) {
            auto const cell_index{encoded_cell_index.value()};
            auto const element{static_cast<std::size_t>(cell_index)};
            entry_count += dynamic_cell_counts_[element];
            dynamic_cell_offsets_[element] = entry_count;
        }

        dynamic_aabbs_.reset();
        dynamic_aabbs_.add_uninitialised(entry_count);
        dynamic_entities_.resize(static_cast<std::size_t>(entry_count));
    }

    {
        SANDBOX_PROFILE_SCOPE("scatter entities");

        auto const entity_cell_data{entity_cell_data_.const_view()};
        auto const entity_count{entity_cell_data.num()};

        auto const aabb_output{dynamic_aabbs_.view()};
        auto const min_points{entity_cell_data.min_points().resolve()};
        auto const max_points{entity_cell_data.max_points().resolve()};
        auto const min_cells{entity_cell_data.min_cells().resolve()};
        auto const max_cells{entity_cell_data.max_cells().resolve()};
        auto const output_min_points{aabb_output.min_points().resolve()};
        auto const output_max_points{aabb_output.max_points().resolve()};
        auto const entity_ids{entity_cell_data.entity_ids()};

        // Fill from each cell's end in reverse to preserve entity order and restore start offsets.
        for (auto remaining{entity_count}; remaining > 0; --remaining) {
            auto const entity_index{remaining - 1};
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
                        auto const destination{
                            --dynamic_cell_offsets_[static_cast<std::size_t>(cell_index)]};
                        dynamic_entities_[static_cast<std::size_t>(destination)] =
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

void SpatialQueryManager::write_entity_bounds(collision::entity_cell_data::View const& output,
                                              collision::EntityAabbRow const output_row,
                                              EntityId const id,
                                              WorldAabb const bounds) {
    auto const spec{grid_spec()};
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
                auto& count{dynamic_cell_counts_[static_cast<std::size_t>(cell_index)]};
                if (count == 0) {
                    dynamic_non_empty_cell_indices_.emplace_back(
                        static_cast<collision::CellIndex::value_type>(cell_index));
                }
                ++count;
            }
            row_index += row_stride;
        }
        plane_index += plane_stride;
    }
}

auto SpatialQueryManager::count_overlaps(WorldAabb const& query_bounds,
                                         collision::CellCoordBounds const cells,
                                         EntityId const ignored_entity) const
    -> collision::OverlapEntryCount {
    collision::OverlapEntryCount dynamic_count{};
    bool overlaps_static{};
    auto const spec{spec_.get()};
    auto const [min_coord, max_coord]{cells};

    auto const overlaps_query{
        [&query_bounds](Vector3f const candidate_min, Vector3f const candidate_max) {
            return query_bounds.min.x() <= candidate_max.x() &&
                   query_bounds.max.x() >= candidate_min.x() &&
                   query_bounds.min.y() <= candidate_max.y() &&
                   query_bounds.max.y() >= candidate_min.y() &&
                   query_bounds.min.z() <= candidate_max.z() &&
                   query_bounds.max.z() >= candidate_min.z();
        }};

    auto const static_aabbs{static_aabbs_.const_view()};
    auto const static_min_points{static_aabbs.min_points().resolve()};
    auto const static_max_points{static_aabbs.max_points().resolve()};

    auto const entity_aabbs{dynamic_aabbs_.const_view()};
    auto const entity_min_points{entity_aabbs.min_points().resolve()};
    auto const entity_max_points{entity_aabbs.max_points().resolve()};

    auto const dimensions{spec.dimensions};
    auto const row_stride{dimensions.x()};
    auto const plane_stride{row_stride * dimensions.y()};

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
                auto const begin{dynamic_cell_offsets_[element]};
                auto const end{begin + dynamic_cell_counts_[element]};
                for (auto row{begin}; row < end; ++row) {
                    if (dynamic_entities_[row] == ignored_entity) {
                        continue;
                    }

                    auto const minimum{entity_min_points[row]};
                    // Count a spanning entity only in the first cell shared with the query.
                    if (overlaps_query(minimum, entity_max_points[row]) &&
                        component_max(min_coord, collision::to_cell_coord(spec, minimum)) ==
                            collision::CellCoord{x, y, z}) {
                        ++dynamic_count;
                    }
                }

                if (overlaps_static) {
                    continue;
                }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
                auto const static_indices{static_aabb_indices_for_cell(collision::CellIndex{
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
            row_index += row_stride;
        }
        plane_index += plane_stride;
    }

    return dynamic_count + (overlaps_static ? 1u : 0u);
}

void SpatialQueryManager::detect_overlaps(FrameArray<collision::OverlapEntryCount>& counts) const {
    SANDBOX_PROFILE_SCOPE("SpatialQueryManager::detect_overlaps");

    auto const bounds{entity_collision_bounds()};
    auto const entity_count{bounds.num()};
    counts.set_num(entity_count);

    auto const ids{bounds.entity_ids()};
    auto const min_points{bounds.min_points().resolve()};
    auto const max_points{bounds.max_points().resolve()};
    auto const min_cells{bounds.min_cells().resolve()};
    auto const max_cells{bounds.max_cells().resolve()};

    constexpr std::uint32_t grain_size{64};
    auto const range{oneapi::tbb::blocked_range<std::uint32_t>{0, entity_count, grain_size}};
    oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
        SANDBOX_PROFILE_SCOPE("overlap_count_chunk");
        auto const end{chunk.end()};
        for (auto row{chunk.begin()}; row < end; ++row) {
            counts[row] = count_overlaps(
                {min_points[row], max_points[row]}, {min_cells[row], max_cells[row]}, ids[row]);
        }
    });
}

auto SpatialQueryManager::entity_collision_bounds() const
    -> collision::EntityCellData::CompactConstView {
    return entity_cell_data_.const_view();
}

auto SpatialQueryManager::static_collision_bounds() const
    -> collision::WorldAabbs::CompactConstView {
    return static_aabbs_.const_view();
}

}
