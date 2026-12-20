#include <ioj/sim/explosions/explosions.h>

#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/damage_queue.h>

namespace ioj::sim {
void ExplosionSystem::resolve(CollisionGrid const& collision_grid,
                              DamageQueue& damage,
                              std::pmr::vector<ExplosionEvent>& events) {

    for (auto const& request : requests_) {
        auto const& blast{configurations_[request.configuration]};
        events.push_back({request.location, request.configuration});
        collision_grid.for_each_entity_intersecting_sphere(
            request.location, blast.radius, [&](EntityId id) {
                damage.add(id, blast.damage, request.instigator);
            });
    }
    requests_.clear();
}
}
