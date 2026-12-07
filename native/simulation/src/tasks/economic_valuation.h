#pragma once

#include <ioj/math_types.h>
#include <ioj/sim/tasks/task_manager.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
class LevelReadAccess;
}

namespace ioj::sim::tasks {
struct EconomicGuardSite {
    Team team;
    std::size_t cell;
    float demand;
    float largest_stream{};
    EntityId hauler{};
    Vector3d centre{};
    float hostile_force{};
    float coverage{};
    float committed{};
};

auto value_economy(LevelReadAccess level,
                   InfluenceGrid const& grid,
                   TeamArray<EconomicStats>& stats,
                   std::pmr::vector<std::uint32_t>& power_node_bonuses,
                   std::pmr::memory_resource& scratch) -> std::pmr::vector<EconomicGuardSite>;
}
