#include <ioj/sim/explosions/explosions.h>

#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>

namespace ioj::sim {
void ExplosionSystem::resolve(SpatialQueryManager const& spatial,
                              DamageQueue& damage,
                              std::pmr::vector<ExplosionEvent>& events) {

    for (auto const& request : requests_) {
        auto const& blast{configurations_[request.configuration]};
        events.push_back({request.location, request.configuration});
        spatial.for_each_entity_intersecting_sphere(
            request.location, blast.radius, [&](EntityId id) {
                auto const hit{damage.append_uninitialised(1)};
                hit.damaged_entities()[0] = id;
                hit.damage_amounts()[0] = blast.damage;
                hit.instigators()[0] = request.instigator;
            });
    }
    requests_.clear();
}
}
