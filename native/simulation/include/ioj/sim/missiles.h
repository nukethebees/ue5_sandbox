#pragma once
#include <ioj/settings/ordnance.h>
#include <ioj/sim/missile_entities.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
class ExplosionQueue;
struct SpatialQueryManager;

class Missiles {
  public:
    explicit Missiles(std::pmr::memory_resource& memory)
        : entities_{memory}
        , removals_{&memory} {}
    void initialise(settings::Missiles config) { config_ = config; }
    void prepare_tick(float dt);
    void request_launch(Vector3f origin, Vector3f direction, EntityId player);
    void simulate(float dt,
                  SpatialQueryManager const& spatial,
                  ExplosionQueue& explosions,
                  std::pmr::memory_resource& scratch);
    void commit_removals();
    auto entities() const { return entities_.const_view(); }

  private:
    settings::Missiles config_{};
    MissileEntities entities_;
    std::pmr::vector<std::uint32_t> removals_;
    Vector3f origin_{};
    Vector3f direction_{};
    EntityId pending_player_{};
    double cooldown_{};
};
}
