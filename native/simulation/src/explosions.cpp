#include <ioj/sim/explosions.h>

#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>

namespace ioj::sim {
void Explosions::resolve(SpatialQueryManager const& spatial,
                         DamageQueue& damage,
                         std::pmr::vector<ExplosionEvent>& events,
                         std::pmr::memory_resource& scratch) {
    std::pmr::vector<EntityId> recipients{&scratch};
    for (auto const& request : requests_) {
        auto const& blast{configurations_[request.configuration]};
        events.push_back({request.location, request.configuration});
        recipients.clear();
        spatial.collect_intersecting_boxes(request.location, blast.radius, recipients);
        if (recipients.size() > damage.remaining_capacity()) {
            damage.reserve_additional(recipients.size());
        }
        for (auto const id : recipients) {
            damage.add(id, blast.damage, request.instigator);
        }
    }
    requests_.clear();
}
}
