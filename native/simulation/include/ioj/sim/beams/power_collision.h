#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/world_aabb.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
class DamageQueue;
class LevelReadAccess;
struct EconomySettings;
struct SpatialQueryManager;
}

namespace ioj::sim::beams {
class EnergyBeams;

class PowerCollision {
  public:
    PowerCollision(EconomySettings const& settings, std::pmr::memory_resource& memory);

    void capture_starting_bounds(LevelReadAccess level,
                                 SpatialQueryManager const& spatial,
                                 EntityTypeSizes const& previously_issued);
    void damage_links(EnergyBeams const& beams,
                      SpatialQueryManager const& spatial,
                      SimTick tick,
                      DamageQueue& damage,
                      std::pmr::memory_resource& scratch) const;

  private:
    std::int32_t damage_per_check_{};
    std::uint32_t interval_{};
    EnumArray<std::pmr::vector<WorldAABB>, EntityType> starting_bounds_;
};
}
