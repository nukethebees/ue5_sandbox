#pragma once
#include <ioj/settings/ordnance.h>
#include <ioj/sim/missile_entities.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
using MissileIndex = std::uint32_t;
class Explosions;
class EntityLookupTables;
struct SpatialQueryManager;

// Captures the launch transform and damage attribution until the next tick.
struct MissileLaunchRequest {
    Vector3f origin;
    Vector3f direction;
    EntityId instigator;
};

// Advances unguided projectiles independently of their launchers.
class Missiles {
  public:
    explicit Missiles(std::pmr::memory_resource& memory)
        : entities_{memory}

        , launches_{&memory} {}
    void initialise(settings::Missiles config, float tick_period) {
        max_distance_ = config.max_distance;
        distance_per_tick_ = config.projectile_speed * tick_period;
    }
    void commit_launches();
    void request_launch(MissileLaunchRequest request) { launches_.push_back(request); }
    void simulate(SpatialQueryManager const& spatial,
                  EntityLookupTables const& lookups,
                  Explosions& explosions,
                  std::pmr::vector<MissileIndex>& removals,
                  std::pmr::memory_resource& scratch);
    void commit_removals(std::pmr::vector<MissileIndex>& removals);
    auto entities() const { return entities_.const_view(); }

  private:
    float max_distance_{};
    MissileEntities entities_;

    std::pmr::vector<MissileLaunchRequest> launches_;
    float distance_per_tick_{};
};
}
