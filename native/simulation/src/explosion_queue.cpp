#include <ioj/sim/explosion_queue.h>

#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>

namespace ioj::sim {
void ExplosionQueue::resolve(SpatialQueryManager const& spatial,
                             DamageQueue& damage,
                             std::pmr::vector<ExplosionEvent>& events,
                             std::pmr::memory_resource& scratch) {
    std::pmr::vector<EntityId> recipients{&scratch};
    for (auto const& request : due_) {
        events.push_back(request.event);
        recipients.clear();
        spatial.collect_intersecting_boxes(
            request.event.location, request.blast.radius, recipients);
        if (recipients.size() > damage.remaining_capacity()) {
            damage.reserve_additional(recipients.size());
        }
        for (auto const id : recipients) {
            damage.add(id, request.blast.damage, request.instigator);
        }
    }
    due_.clear();
}
}
