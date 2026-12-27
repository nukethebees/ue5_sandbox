#pragma once

#include <ioj/enum_array.h>
#include <ioj/settings/ordnance.h>
#include <ioj/sim/explosions/explosion_request.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/levels/explosion_event.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim {
class HealthManager;
struct SpatialQueryManager;

// Resolves queued blasts against the published collision grid.
class ExplosionSystem {
  public:
    explicit ExplosionSystem(std::pmr::memory_resource& memory)
        : requests_{&memory} {}

    void initialise(settings::Explosion mine, settings::Explosion missile) {
        configurations_[BlastKind::Mine] = mine;
        configurations_[BlastKind::Missile] = missile;
    }
    void enqueue(ExplosionRequest request) { requests_.push_back(request); }
    void resolve(SpatialQueryManager const& spatial,
                 HealthManager& health_manager,
                 std::pmr::vector<ExplosionEvent>& events);

  private:
    EnumArray<settings::Explosion, BlastKind> configurations_{};
    std::pmr::vector<ExplosionRequest> requests_;
};
}
