#include "ioj/sim/collision/collision_grid_static_storage.h"

#include <ioj/diagnostics.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/profiling.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <utility>
#include <vector>

namespace ioj::sim::collision {
/* **************************************** */
// Storage lifecycle and building
/* **************************************** */
void CollisionGridStaticStorage::rebuild(ValidCollisionGridSpec const grid,
                                         WorldAABBs static_aabbs,
                                         std::pmr::memory_resource& scratch) {
    SANDBOX_PROFILE_SCOPE("CollisionGridStaticStorage::rebuild");

    aabbs_ = std::move(static_aabbs);
    range_offsets_.clear();
    range_counts_.clear();
    aabb_indices_.clear();

    if (aabbs_.is_empty()) {
        cell_range_indices_.clear();
        return;
    }

    auto const spec{grid.get()};
    auto const cell_count{num_cells(spec).value()};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};
    cell_range_indices_.assign(static_cast<std::size_t>(cell_count), invalid_cell_range_index);
    std::pmr::vector<CellMembershipCount> cell_counts(static_cast<std::size_t>(cell_count),
                                                      &scratch);

    auto const aabbs{aabbs_.const_view()};
    auto const aabb_count{aabbs.num()};
    auto const min_points{aabbs.min_points().resolve()};
    auto const max_points{aabbs.max_points().resolve()};

    // Count AABB/cell membership and validate covered bounds.
    for (StaticGeometryIndex::value_type aabb_index{}; aabb_index < aabb_count; ++aabb_index) {
        auto const min_point{min_points[aabb_index]};
        auto const max_point{max_points[aabb_index]};
        auto const [min_cell, max_cell]{to_cell_coord_bounds(spec, min_point, max_point)};
        if (!is_cell_coord_in_bounds(spec, min_cell) || !is_cell_coord_in_bounds(spec, max_cell)) {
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
                    ++cell_counts[static_cast<std::size_t>(cell_index)];
                }
                row_index += row_stride;
            }
            plane_index += plane_stride;
        }
    }

    // Build compact ranges for occupied cells.
    std::int64_t membership_count{};
    for (CellIndex::value_type cell_index{}; cell_index < cell_count; ++cell_index) {
        auto const count{cell_counts[static_cast<std::size_t>(cell_index)]};
        if (count == 0) {
            continue;
        }

        cell_range_indices_[static_cast<std::size_t>(cell_index)] =
            static_cast<CellRangeIndex>(range_offsets_.size());
        assert(std::in_range<RangeOffset>(membership_count + count));
        range_offsets_.push_back(static_cast<RangeOffset>(membership_count));
        assert(std::in_range<RangeCount>(count));
        range_counts_.push_back(static_cast<RangeCount>(count));
        membership_count += count;
    }

    // Fill packed AABB indices using range offsets as write cursors.
    aabb_indices_.resize(static_cast<std::size_t>(membership_count));
    std::pmr::vector<RangeOffset> write_indices{range_offsets_, &scratch};
    for (StaticGeometryIndex::value_type aabb_index{}; aabb_index < aabb_count; ++aabb_index) {
        assert(aabb_index < invalid_aabb_index);
        auto const packed_index{static_cast<AabbIndex>(aabb_index)};
        auto const min_point{min_points[aabb_index]};
        auto const max_point{max_points[aabb_index]};
        auto const [min_cell, max_cell]{to_cell_coord_bounds(spec, min_point, max_point)};
        auto plane_index{min_cell.x() + min_cell.y() * row_stride + min_cell.z() * plane_stride};
        auto const max_x{max_cell.x()};
        auto const max_y{max_cell.y()};
        auto const max_z{max_cell.z()};

        for (auto z{min_cell.z()}; z <= max_z; ++z) {
            auto row_index{plane_index};
            for (auto y{min_cell.y()}; y <= max_y; ++y) {
                auto cell_index{row_index};
                for (auto x{min_cell.x()}; x <= max_x; ++x, ++cell_index) {
                    auto const range_index{
                        cell_range_indices_[static_cast<std::size_t>(cell_index)]};
                    auto& write_index{write_indices[static_cast<std::size_t>(range_index)]};
                    aabb_indices_[static_cast<std::size_t>(write_index++)] = packed_index;
                }
                row_index += row_stride;
            }
            plane_index += plane_stride;
        }
    }
}

/* **************************************** */
// Accessors
/* **************************************** */
auto CollisionGridStaticStorage::aabbs() const noexcept -> WorldAABBs const& {
    return aabbs_;
}
auto CollisionGridStaticStorage::aabb_indices_for_cell(CellIndex const cell_index) const noexcept
    -> std::span<AabbIndex const> {
    if (static_cast<std::size_t>(cell_index.value()) >= cell_range_indices_.size()) {
        return {};
    }

    auto const range_index{cell_range_indices_[static_cast<std::size_t>(cell_index.value())]};
    if (range_index == invalid_cell_range_index) {
        return {};
    }
    auto const element{static_cast<std::size_t>(range_index)};
    return std::span{aabb_indices_}.subspan(range_offsets_[element], range_counts_[element]);
}
} // namespace collision
