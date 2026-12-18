#include "ioj/sim/overlap_handler.h"

#include <ioj/sim/damage_queue.h>

#include <sandbox/profiling/scope.h>

#include <cstdint>

namespace ioj::sim {
void OverlapHandler::handle(collision::EntityEntityOverlaps::CompactConstView const entity_overlaps,
                            std::span<EntityId const> const static_entities,
                            DamageQueue& events) const {
    SANDBOX_PROFILE_SCOPE("OverlapHandler::handle");

    auto const first_entities{entity_overlaps.first_entities()};
    auto const second_entities{entity_overlaps.second_entities()};
    events.reserve_additional(2 * first_entities.size() + static_entities.size());

    auto const entity_pair_count{entity_overlaps.num()};
    for (std::uint32_t index{}; index < entity_pair_count; ++index) {
        events.add(first_entities[index], damage_per_overlap_detection_, {});
        events.add(second_entities[index], damage_per_overlap_detection_, {});
    }

    for (auto const id : static_entities) {
        events.add(id, damage_per_overlap_detection_, {});
    }
}
}
