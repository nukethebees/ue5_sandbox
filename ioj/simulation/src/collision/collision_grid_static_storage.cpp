#include "ioj/sim/collision/collision_grid_static_storage.h"

#include <ioj/diagnostics.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/profiling.h>

#include <algorithm>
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
    std::ranges::fill(cell_offsets_, 0u);

    auto const spec{grid.get()};
    auto const row_stride{spec.dimensions.x()};
    auto const plane_stride{row_stride * spec.dimensions.y()};

    auto const aabbs{aabbs_.const_view()};
    auto const aabb_count{aabbs.num()};
    auto const min_points{aabbs.min_points().resolve()};
    auto const max_points{aabbs.max_points().resolve()};

    // Count AABB/cell membership and validate covered bounds.
    for (std::uint32_t aabb_index{}; aabb_index < aabb_count; ++aabb_index) {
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
                    ++cell_offsets_[static_cast<std::size_t>(cell_index) + 1];
                }
                row_index += row_stride;
            }
            plane_index += plane_stride;
        }
    }

    std::uint64_t membership_count{};
    for (auto& offset : cell_offsets_) {
        membership_count += offset;
        assert(std::in_range<std::uint32_t>(membership_count));
        offset = static_cast<std::uint32_t>(membership_count);
    }

    aabb_indices_.resize(cell_offsets_.back());
    std::pmr::vector<std::uint32_t> write_indices{
        cell_offsets_.begin(), cell_offsets_.end() - 1, &scratch};
    for (std::uint32_t aabb_index{}; aabb_index < aabb_count; ++aabb_index) {
        assert(std::in_range<AabbIndex>(aabb_index));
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
                    auto& write_index{write_indices[static_cast<std::size_t>(cell_index)]};
                    aabb_indices_[write_index++] = packed_index;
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
    auto const cell{static_cast<std::size_t>(cell_index.value())};
    auto const begin{cell_offsets_[cell]};
    return std::span{aabb_indices_}.subspan(begin, cell_offsets_[cell + 1] - begin);
}
} // namespace collision
