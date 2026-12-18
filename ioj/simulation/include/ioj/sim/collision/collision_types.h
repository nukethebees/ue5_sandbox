#pragma once

#include <cstdint>
#include <limits>

namespace ioj::sim::collision {
using OverlapEntryCount = std::uint32_t;
using EntityAabbRow = std::uint32_t;

inline constexpr EntityAabbRow invalid_entity_aabb_row{std::numeric_limits<EntityAabbRow>::max()};
} // namespace ioj::sim::collision
