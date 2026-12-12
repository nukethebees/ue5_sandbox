#pragma once
#include <ioj/settings/ordnance.h>
#include <ioj/sim/missile_entities.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
class ExplosionQueue;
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
        , removals_{&memory}
        , launches_{&memory} {}
    void initialise(settings::Missiles config, float tick_period) {
        config_ = config;
        distance_per_tick_ = config.projectile_speed * tick_period;
    }
    void commit_launches();
    void request_launch(MissileLaunchRequest request) { launches_.push_back(request); }
    void simulate(SpatialQueryManager const& spatial,
                  ExplosionQueue& explosions,
                  std::pmr::memory_resource& scratch);
    void commit_removals();
    auto entities() const { return entities_.const_view(); }

  private:
    settings::Missiles config_{};
    MissileEntities entities_;
    std::pmr::vector<std::uint32_t> removals_;
    std::pmr::vector<MissileLaunchRequest> launches_;
    float distance_per_tick_{};
};
}
