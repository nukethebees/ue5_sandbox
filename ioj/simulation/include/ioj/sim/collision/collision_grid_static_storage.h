#pragma once

#include "ioj/sim/collision/collision_grid.h"
#include "ioj/sim/collision/collision_types.h"
#include "ioj/sim/collision/world_aabbs.h"
#include <ioj/levels/collision_grid_geometry.h>

#include <cstdint>
#include <expected>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::collision {
enum class StaticGridBuildErrorCode : std::uint8_t {
    AabbOutOfBounds,
    CellCountOverflow,
    MembershipCountOverflow,
    InconsistentWriteIndex,
};

struct StaticGridBuildError {
    using MembershipCount = std::int64_t;

    StaticGridBuildErrorCode code;
    StaticGeometryIndex aabb_index{invalid_static_geometry_index};
    CellIndex cell_index{invalid_cell_index};
    MembershipCount count{};
};

// Index static AABBs by occupied grid cell.
class CollisionGridStaticStorage {
  public:
    using CellRangeIndex = std::uint32_t;
    using AabbIndex = std::uint16_t;
    using RangeOffset = std::uint32_t;
    using RangeCount = std::uint16_t;
    using CellMembershipCount = std::uint32_t;

    static constexpr CellRangeIndex invalid_cell_range_index{
        std::numeric_limits<std::uint32_t>::max()};

    static constexpr AabbIndex invalid_aabb_index{std::numeric_limits<AabbIndex>::max()};

    /* **************************************** */
    // Storage lifecycle and building
    /* **************************************** */
    explicit CollisionGridStaticStorage(std::pmr::memory_resource& memory)
        : aabbs_{memory}
        , cell_range_indices_{&memory}
        , range_offsets_{&memory}
        , range_counts_{&memory}
        , aabb_indices_{&memory} {}

    [[nodiscard]] auto rebuild(ValidCollisionGridSpec grid,
                               WorldAABBs static_aabbs,
                               std::pmr::memory_resource& scratch)
        -> std::expected<void, StaticGridBuildError>;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    [[nodiscard]] auto aabbs() const noexcept -> WorldAABBs const&;
    [[nodiscard]] auto aabb_indices_for_cell(CellIndex cell_index) const noexcept
        -> std::span<AabbIndex const>;
  private:
    /* **************************************** */
    // State
    /* **************************************** */
    // Grid cell -> cell_range_indices_[cell] -> packed occupied-cell range.
    // Range -> range_offsets_/range_counts_ -> aabb_indices_ slice -> aabbs_.
    // Empty cells map to invalid_cell_range_index.
    WorldAABBs aabbs_;
    std::pmr::vector<CellRangeIndex> cell_range_indices_;
    std::pmr::vector<RangeOffset> range_offsets_;
    std::pmr::vector<RangeCount> range_counts_;
    std::pmr::vector<AabbIndex> aabb_indices_;
};
} // namespace ioj::sim::collision
