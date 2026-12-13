#pragma once
#include <ioj/settings/ordnance.h>
#include <ioj/sim/missile_entities.h>
#include <ioj/sim/missile_launch_requests.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
using MissileIndex = std::uint32_t;
class ExplosionSystem;
class EntityLookupTables;
struct SpatialQueryManager;

// Advances unguided projectiles independently of their launchers.
class Missiles {
  public:
    explicit Missiles(std::pmr::memory_resource& memory)
        : entities_{memory}
        , launches_{memory} {}
    void initialise(settings::Missiles config, float tick_period) {
        max_distance_ = config.max_distance;
        distance_per_tick_ = config.projectile_speed * tick_period;
    }
    void commit_launches();
    void request_launch(Vector3f origin, Vector3f direction, EntityId instigator) {
        launches_.add(origin, direction, instigator);
    }
    void simulate(SpatialQueryManager const& spatial,
                  EntityLookupTables const& lookups,
                  ExplosionSystem& explosions,
                  std::pmr::vector<MissileIndex>& removals,
                  std::pmr::memory_resource& scratch);
    void commit_removals(std::span<MissileIndex const> removals);
    auto entities() const { return entities_.const_view(); }

  private:
    float max_distance_{};
    MissileEntities entities_;

    MissileLaunchRequests launches_;
    float distance_per_tick_{};
};
}
