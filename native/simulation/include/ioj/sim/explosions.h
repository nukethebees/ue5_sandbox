#pragma once

#include <ioj/settings/ordnance.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/levels/explosion_event.h>

#include <array>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
class DamageQueue;
struct SpatialQueryManager;

// Preserve attribution after the projectile has been removed.
struct ExplosionRequest {
    Vector3f location;
    ExplosionConfigIndex configuration;
    EntityId instigator{};
};

// Resolves queued blasts against the published collision grid.
class Explosions {
  public:
    explicit Explosions(std::pmr::memory_resource& memory)
        : requests_{&memory} {}

    void initialise(settings::Explosion mine, settings::Explosion missile) {
        configurations_[mine_explosion] = mine;
        configurations_[missile_explosion] = missile;
    }
    void enqueue(ExplosionRequest request) { requests_.push_back(request); }
    void resolve(SpatialQueryManager const& spatial,
                 DamageQueue& damage,
                 std::pmr::vector<ExplosionEvent>& events,
                 std::pmr::memory_resource& scratch);

  private:
    std::array<settings::Explosion, explosion_config_count> configurations_{};
    std::pmr::vector<ExplosionRequest> requests_;
};
}
