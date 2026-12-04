#pragma once

#include <ioj/sim/entities/motion_table.h>

#include <cstddef>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::tasks {
struct FighterSquad;
class InfluenceGrid;

// Squad slots are persistent. std::dynamic_extent denotes a squad with no defence order.
void plan_squad_defence(InfluenceGrid& grid,
                        std::span<FighterSquad const> squads,
                        std::span<std::size_t const> spare_indices,
                        LocationTable::const_view_type fighter_locations,
                        std::pmr::vector<std::size_t>& squad_cells,
                        std::pmr::memory_resource& scratch);
}
