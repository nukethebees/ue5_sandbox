#pragma once

#include <ioj/settings/ordnance.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/levels/explosion_event.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim {
class DamageQueue;
struct SpatialQueryManager;

struct ExplosionRequest {
    ExplosionEvent event;
    settings::Explosion blast;
    EntityId instigator{};
};

class ExplosionQueue {
  public:
    explicit ExplosionQueue(std::pmr::memory_resource& memory)
        : pending_{&memory}
        , due_{&memory} {}

    void enqueue(ExplosionRequest request) { pending_.push_back(request); }
    void prepare_tick() { pending_.swap(due_); }
    void resolve(SpatialQueryManager const& spatial,
                 DamageQueue& damage,
                 std::pmr::vector<ExplosionEvent>& events,
                 std::pmr::memory_resource& scratch);

  private:
    std::pmr::vector<ExplosionRequest> pending_;
    std::pmr::vector<ExplosionRequest> due_;
};
}
