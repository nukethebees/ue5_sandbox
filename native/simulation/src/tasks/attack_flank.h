#pragma once

#include <ioj/levels/team.h>
#include <ioj/vector.h>

#include <cstdint>
#include <optional>

namespace ioj::sim::tasks {
class InfluenceGrid;

auto attack_flank_cell(InfluenceGrid const& grid, Team team, Vector3d start, Vector3d target)
    -> std::optional<std::uint32_t>;
}
