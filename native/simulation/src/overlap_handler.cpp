#include "ioj/sim/overlap_handler.h"

#include <ioj/sim/damage_queue.h>

namespace ioj::sim {
void OverlapHandler::handle(collision::DetectedOverlapsView const overlaps,
                            DamageQueue& events) const {
    overlaps.entity_static_overlaps.validate();

    auto const append_damage = [&](EntityId id) {
        if (is_damageable(id.entity_type())) {
            events.add(id, damage_per_overlap_detection_, {});
        }
    };

    auto const entity_pair_count{overlaps.entity_entity_overlaps.num()};
    auto const first_entities{overlaps.entity_entity_overlaps.first_entities()};
    auto const second_entities{overlaps.entity_entity_overlaps.second_entities()};
    for (std::uint32_t index{}; index < entity_pair_count; ++index) {
        append_damage(first_entities[index]);
        append_damage(second_entities[index]);
    }

    auto const static_overlap_count{overlaps.entity_static_overlaps.num()};
    auto const static_entities{overlaps.entity_static_overlaps.entities()};
    for (std::uint32_t index{}; index < static_overlap_count; ++index) {
        append_damage(static_entities[index]);
    }
}
}
