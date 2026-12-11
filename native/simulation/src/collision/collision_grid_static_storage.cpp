#include "ioj/sim/collision/collision_grid_static_storage.h"

#include <ioj/expected.h>
#include <ioj/sim/profiling.h>

#include <cassert>
#include <cstddef>
#include <limits>
#include <memory_resource>
#include <utility>
#include <vector>

namespace ioj::sim::collision {
/* **************************************** */
// Storage lifecycle and building
/* **************************************** */
void CollisionGridStaticStorage::reset() noexcept {
    aabbs_.reset();
    directory_.clear();
    aabb_indices_.clear();
}
void CollisionGridStaticStorage::set_aabbs(WorldAABBs aabbs) {
    aabbs_ = std::move(aabbs);
}
auto CollisionGridStaticStorage::rebuild(CollisionGridSpec const spec, std::pmr::memory_resource&)
    -> std::expected<void, StaticGridBuildError> {
    using Result = std::expected<void, StaticGridBuildError>;
    SANDBOX_PROFILE_SCOPE("CollisionGridStaticStorage::rebuild");
    assert(is_configured(spec));
    directory_.configure(spec);
    auto const aabbs{aabbs_.const_view()};
    auto const count{aabbs.num()};
    if (count > invalid_aabb_index) {
        fatal_error("Static collision has too many boxes for the uint16 geometry index");
    }

    auto const minimum{aabbs.view_min_points().resolve()};
    auto const maximum{aabbs.view_max_points().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const cells{to_cell_coord_bounds(spec, minimum[i], maximum[i])};
        if (!is_cell_coord_in_bounds(spec, cells.min) ||
            !is_cell_coord_in_bounds(spec, cells.max)) {
            return ioj::err<Result>(StaticGridBuildError{
                .code = StaticGridBuildErrorCode::AabbOutOfBounds,
                .aabb_index = StaticGeometryIndex{i},
                .cell = !is_cell_coord_in_bounds(spec, cells.min) ? cells.min : cells.max,
            });
        }
        auto const membership{covered_cell_count(cells.min, cells.max)};
        if (!directory_.accept_members(membership, std::numeric_limits<std::uint32_t>::max())) {
            return ioj::err<Result>(StaticGridBuildError{
                .code = StaticGridBuildErrorCode::MembershipCountOverflow,
                .aabb_index = StaticGeometryIndex{i},
                .count = static_cast<std::int64_t>(membership),
            });
        }
        visit_cells(cells.min, cells.max, [&](CellCoord cell) { directory_.count_member(cell); });
    }

    aabb_indices_.resize(directory_.index_members(std::numeric_limits<std::uint32_t>::max()));
    for (std::uint32_t i{}; i < count; ++i) {
        auto const cells{to_cell_coord_bounds(spec, minimum[i], maximum[i])};
        visit_cells(cells.min, cells.max, [&](CellCoord cell) {
            aabb_indices_[directory_.next_destination(cell)] = static_cast<AabbIndex>(i);
        });
    }
    return {};
}

auto CollisionGridStaticStorage::aabbs() const noexcept -> WorldAABBs const& {
    return aabbs_;
}
auto CollisionGridStaticStorage::aabb_indices_for_cell(CellCoord const cell) const noexcept
    -> std::span<AabbIndex const> {
    auto const* range{directory_.range(cell)};
    return range ? std::span{aabb_indices_}.subspan(range->offset, range->count)
                 : std::span<AabbIndex const>{};
}
}
