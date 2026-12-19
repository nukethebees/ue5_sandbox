#pragma once

#include "ioj/sim/collision/collision_scalar_types.h"
#include "ioj/sim/collision/world_aabbs.h"
#include <ioj/levels/collision_grid_geometry.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::collision {
class CollisionGridStaticStorage {
  public:
    using AabbIndex = std::uint16_t;

    /* **************************************** */
    // Storage lifecycle and building
    /* **************************************** */
    CollisionGridStaticStorage(std::size_t const cell_count, std::pmr::memory_resource& memory)
        : aabbs_{memory}
        , cell_offsets_{cell_count + 1, &memory}
        , aabb_indices_{&memory} {}

    void rebuild(ValidCollisionGridSpec grid,
                 WorldAABBs static_aabbs,
                 std::pmr::memory_resource& scratch);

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
    WorldAABBs aabbs_;
    std::pmr::vector<std::uint32_t> cell_offsets_;
    std::pmr::vector<AabbIndex> aabb_indices_;
};
} // namespace ioj::sim::collision
