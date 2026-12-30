#pragma once

#include <ioj/enum_array.h>
#include <ioj/settings/ordnance.h>
#include <ioj/sim/explosions/explosion_request.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/levels/explosion_event.h>
#include <ioj/virtual_array.h>

namespace ioj::sim {
class HealthManager;
struct SpatialQueryManager;

// Resolves queued blasts against the published collision grid.
class ExplosionSystem {
  public:
    void initialise(settings::Explosion mine, settings::Explosion missile) noexcept {
        configurations_[BlastKind::Mine] = mine;
        configurations_[BlastKind::Missile] = missile;
    }
    void enqueue(ExplosionRequest request) noexcept { requests_.push_back(request); }
    void resolve(SpatialQueryManager const& spatial,
                 HealthManager& health_manager,
                 VirtualArray<ExplosionEvent>& events) noexcept;

  private:
    EnumArray<settings::Explosion, BlastKind> configurations_{};
    VirtualArray<ExplosionRequest> requests_;
};
}
