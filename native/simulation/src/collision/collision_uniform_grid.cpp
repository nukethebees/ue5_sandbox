#include "ioj/sim/collision/collision_uniform_grid.h"

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/collision/grid_traversal.h>
#include <ioj/sim/collision/line_trace_batch.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>
#include <ioj/vector_value_math.h>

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
auto CollisionUniformGrid::num_cells() const -> GridCellCount {
    return collision::num_cells(spec_);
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

    auto const result{static_storage_.rebuild(spec_, scratch)};
    if (!result) {
        auto const error{result.error()};
        fatal_error(
            std::format("Static collision grid build failed: code={}, AABB={}, cell={}, count={}",
                        std::to_underlying(error.code),
                        error.aabb_index.value(),
                        error.cell_index.value(),
                        error.count));
    }
}

/* **************************************** */
// Entity collision
/* **************************************** */
void CollisionUniformGrid::rebuild_entity_grid(EntityAABBs const& entity_aabbs,
                                               CollisionGridEntities const& entities) {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::rebuild_entity_grid");
    begin_entity_grid();
    auto& storage{entity_storage_};
    auto const& [capitals, fighters, turrets, tables, player, mines, missiles]{entities};
    auto const& shared{tables.shared};
    auto const max_entity_count{static_cast<std::uint64_t>(capitals.num()) + fighters.num() +
                                turrets.num() + missiles.num() + mines.num() + (player ? 1u : 0u)};
    assert(max_entity_count <= EntityCellData::max_capacity);
    storage.rebuild_entity_data.add_uninitialised(static_cast<std::uint32_t>(max_entity_count));
    auto const output{storage.rebuild_entity_data.view().resolve()};
    EntityAabbRow output_row{};

    auto const append_batch{[&](EntityType const type,
                                std::span<EntityId const> const ids,
                                auto locations,
                                auto location_rows,
                                HealthConstView const healths,
                                auto orientation_at) {
        auto& rows{storage.entity_row_to_aabb_row[type]};
        rows.assign(ids.size(), invalid_entity_aabb_row);
        auto const count{static_cast<std::uint32_t>(ids.size())};
        auto const append_row{[&](std::uint32_t const row) {
            rows[row] = output_row;
            write_entity_bounds(
                output,
                output_row++,
                ids[row],
                make_entity_world_bounds(entity_aabbs,
                                         type,
                                         locations[location_rows[ids[row].index()].index()],
                                         orientation_at(ids[row].index())));
        }};
        if (healths.healths.empty()) {
            for (std::uint32_t row{}; row < count; ++row) {
                append_row(row);
            }
        } else {
            for (std::uint32_t row{}; row < count; ++row) {
                if (is_dead(healths.health(ids[row]))) {
                    continue;
                }
                append_row(row);
            }
        }
    }};
    auto& player_rows{storage.entity_row_to_aabb_row[EntityType::PlayerShip]};
    player_rows.assign(player ? 1u : 0u, invalid_entity_aabb_row);
    if (player && player->id.is_valid()) {
        player_rows[0] = output_row;
        write_entity_bounds(
            output,
            output_row++,
            player->id,
            make_entity_world_bounds(
                entity_aabbs, EntityType::PlayerShip, player->location, player->orientation));
    }
    auto const stationary{shared.stationary.const_view().view_locations().resolve()};
    auto const moving{shared.motion.const_view().view_locations().resolve()};
    auto const fixed{shared.fixed.const_view().view_orientations().resolve()};
    auto const turning{shared.turning.const_view().view_current().resolve()};
    auto const orientation{[](auto orientations, auto rows) {
        return [=](std::uint32_t slot) { return orientations[rows[slot].index()]; };
    }};
    auto const missile{shared.missile_lookup.const_view()};
    auto const capital{shared.capital_ship_lookup.const_view()};
    auto const turret{shared.turret_lookup.const_view()};
    auto const fighter{shared.fighter_lookup.const_view()};
    append_batch(EntityType::Mine,
                 mines.entity_ids(),
                 stationary,
                 shared.mine_lookup.const_view().stationary(),
                 {},
                 [](std::uint32_t) { return Quaternion4f{}; });
    append_batch(EntityType::Missile,
                 missiles.entity_ids(),
                 moving,
                 missile.motion(),
                 {},
                 orientation(fixed, missile.fixed()));
    append_batch(EntityType::CapitalShip,
                 capitals.entity_ids(),
                 stationary,
                 capital.stationary(),
                 tables.health_view(EntityType::CapitalShip),
                 orientation(fixed, capital.fixed()));
    append_batch(EntityType::Turret,
                 turrets.entity_ids(),
                 stationary,
                 turret.stationary(),
                 tables.health_view(EntityType::Turret),
                 orientation(fixed, turret.fixed()));
    append_batch(EntityType::Fighter,
                 fighters.entity_ids(),
                 moving,
                 fighter.motion(),
                 tables.health_view(EntityType::Fighter),
                 orientation(turning, fighter.turning()));
    storage.rebuild_entity_data.set_num(output_row);
    finish_entity_grid();
}
void CollisionUniformGrid::begin_entity_grid() {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::begin_entity_grid");
    if (!is_configured()) {
        fatal_error("Cannot rebuild an unconfigured collision grid");
    }

    auto const& spec{spec_};
    auto& storage{entity_storage_};
    auto const dimensions{spec.dimensions};

    for (auto const encoded_cell_index : storage.non_empty_cell_indices) {
        auto const cell_index{encoded_cell_index.value()};
        storage.cell_counts[static_cast<std::size_t>(cell_index)] = 0;
    }

    storage.non_empty_cell_indices.clear();
    auto const cell_count{dimensions.product<std::size_t>()};
    if (storage.cell_counts.size() != cell_count) {
        storage.cell_counts.assign(cell_count, CollisionGridEntityStorage::CellEntryCount{});
    }

    storage.cell_offsets.resize(cell_count);
    storage.cell_write_indices.resize(cell_count);
    storage.rebuild_entity_data.reset();
}
void CollisionUniformGrid::write_entity_bounds(entity_cell_data::View const& output,
                                               EntityAabbRow const output_row,
                                               EntityId const id,
                                               WorldAABB const bounds) {
    auto const& spec{spec_};
    auto& storage{entity_storage_};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};
    auto const entity_type{id.entity_type()};
    auto const [min_coord,
                max_coord]{collision::to_cell_coord_bounds(spec, bounds.min, bounds.max)};
    if (!is_cell_coord_in_bounds(min_coord, max_coord)) {
        fatal_error(
            std::format("Collision-grid entity ID {} type {} has world AABB ({}, {}, {}) through "
                        "({}, {}, {}), cell AABB {} through {}, outside grid dimensions {}",
                        id.raw_value(),
                        std::to_underlying(entity_type),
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
                        static_cast<CellIndex::value_type>(cell_index));
                }
                ++count;
            }
            row_index += row_stride;
        }
        plane_index += plane_stride;
    }
}
void CollisionUniformGrid::finish_entity_grid() {
    auto const& spec{spec_};
    auto& storage{entity_storage_};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};
    {
        SANDBOX_PROFILE_SCOPE("calculate entity cell offsets");

        CollisionGridEntityStorage::CellEntryOffset entry_count{};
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

    auto const row_stride{spec_.dimensions.x()};
    auto const plane_stride{row_stride * spec_.dimensions.y()};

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
                auto const static_indices{static_storage_.aabb_indices_for_cell(
                    CellIndex{static_cast<CellIndex::value_type>(cell_index)})};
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
            }
            row_index += row_stride;
        }
        plane_index += plane_stride;
    }
    return result;
}
void CollisionUniformGrid::trace_aabbs(LineTraceBatch const& traces,
                                       TraceHits::CompactView const& hits,
                                       std::span<EntityId const> const ignored_entities,
                                       EntityAccess const* const lookups) const {
    if (ignored_entities.empty()) {
        trace_aabbs_impl<TraceKind::Line, IgnoredEntityMode::None, TraceEntityFilter::None>(
            traces, hits, {}, {}, lookups);
    } else {
        trace_aabbs_impl<TraceKind::Line, IgnoredEntityMode::PerTrace, TraceEntityFilter::None>(
            traces, hits, ignored_entities, {}, lookups);
    }
}
void CollisionUniformGrid::sweep_aabbs(LineTraceBatch const& centre_paths,
                                       Vector3f const moving_half_extent,
                                       TraceHits::CompactView const& hits,
                                       std::span<EntityId const> const ignored_entities,
                                       TraceEntityFilter const entity_filter) const {
    SANDBOX_PROFILE_SCOPE("CollisionUniformGrid::sweep_aabbs");

    assert(is_nonnegative_finite(moving_half_extent));

    auto const dispatch_filter{[&]<IgnoredEntityMode IgnoredMode>() {
        switch (entity_filter) {
            case TraceEntityFilter::None:
                trace_aabbs_impl<TraceKind::Sweep, IgnoredMode, TraceEntityFilter::None>(
                    centre_paths, hits, ignored_entities, moving_half_extent, nullptr);
                return;
            case TraceEntityFilter::ExcludeFighters:
                trace_aabbs_impl<TraceKind::Sweep, IgnoredMode, TraceEntityFilter::ExcludeFighters>(
                    centre_paths, hits, ignored_entities, moving_half_extent, nullptr);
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
                                            EntityAccess const* const lookups) const {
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
        cell_padding = CellCoord{ceil(moving_half_extent / spec.cell_dimensions)};
    }

    auto const hit_locations{hits.view_locations().resolve()};
    auto const hit_flags{hits.hits()};
    auto const hit_entities{hits.entities()};
    auto const hit_static_indices{hits.static_geometry_indices()};
    auto const half_size{grid_half_size(spec)};
    auto const trace_count{traces.num()};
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
        if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
            ignored_entity = ignored_entities[output_index];
        }

        auto const trace_cell{[&](CellIndex::value_type const cell_index) {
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
                    if (lookups && !lookups->contains(id)) {
                        continue;
                    }
                    if constexpr (IgnoredMode == IgnoredEntityMode::PerTrace) {
                        if (id == ignored_entity) {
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
                        nearest_t = hit_t;
                        nearest_entity = id;
                        nearest_static_index = invalid_static_geometry_index;
                    }
                }
            }

            auto const static_indices{static_storage_.aabb_indices_for_cell(
                CellIndex{static_cast<CellIndex::value_type>(cell_index)})};
            for (auto const static_index : static_indices) {
                auto const static_aabb_index{
                    static_cast<StaticGeometryIndex::value_type>(static_index)};
                auto const hit_t{query_aabb(static_min_points[static_aabb_index],
                                            static_max_points[static_aabb_index])};
                if (hit_t < nearest_t) {
                    nearest_t = hit_t;
                    nearest_entity = EntityId{};
                    nearest_static_index = StaticGeometryIndex{static_aabb_index};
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
            auto const trace_z_range{[&](std::int32_t const x,
                                         std::int32_t const y,
                                         std::int32_t const min_z,
                                         std::int32_t const max_z) {
                auto cell_index{to_index(spec, {x, y, min_z}).value()};
                auto const plane_stride{spec.dimensions.x() * spec.dimensions.y()};
                for (auto z{min_z}; z <= max_z; ++z) {
                    trace_cell(cell_index);
                    cell_index += plane_stride;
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
                return CellCoordBounds{component_max(centre_cell - cell_padding, CellCoord{}),
                                       component_min(centre_cell + cell_padding, max_cell_coord)};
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
                trace_cell(to_index(spec, current_cell).value());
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
