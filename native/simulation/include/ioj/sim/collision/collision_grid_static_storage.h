#pragma once

#include "ioj/sim/collision/chunk_directory.h"
#include "ioj/sim/collision/collision_grid.h"
#include "ioj/sim/collision/collision_types.h"
#include "ioj/sim/collision/world_aabbs.h"

#include <cstdint>
#include <expected>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::collision {
enum class StaticGridBuildErrorCode : std::uint8_t {
    AabbOutOfBounds,
    MembershipCountOverflow,
};

struct StaticGridBuildError {
    using MembershipCount = std::int64_t;

    StaticGridBuildErrorCode code;
    StaticGeometryIndex aabb_index{invalid_static_geometry_index};
    CellCoord cell{};
    MembershipCount count{};
};

// Index static AABBs by occupied grid cell.
class CollisionGridStaticStorage {
  public:
    using AabbIndex = std::uint16_t;
    static constexpr AabbIndex invalid_aabb_index{std::numeric_limits<AabbIndex>::max()};

    /* **************************************** */
    // Storage lifecycle and building
    /* **************************************** */
    explicit CollisionGridStaticStorage(std::pmr::memory_resource& memory)
        : aabbs_{memory}
        , directory_{memory}
        , aabb_indices_{&memory} {}

    void reset() noexcept;
    void set_aabbs(WorldAABBs aabbs);
    [[nodiscard]] auto rebuild(CollisionGridSpec spec, std::pmr::memory_resource& scratch)
        -> std::expected<void, StaticGridBuildError>;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    [[nodiscard]] auto aabbs() const noexcept -> WorldAABBs const&;
    [[nodiscard]] auto aabb_indices_for_cell(CellCoord cell) const noexcept
        -> std::span<AabbIndex const>;
    auto directory() const -> ChunkDirectory const& { return directory_; }
    auto memberships() const -> std::size_t { return aabb_indices_.size(); }
    auto membership_bytes() const -> std::size_t {
        return aabb_indices_.capacity() * sizeof(AabbIndex) + aabbs_.allocated_bytes();
    }
  private:
    WorldAABBs aabbs_;
    ChunkDirectory directory_;
    std::pmr::vector<AabbIndex> aabb_indices_;
};
}
