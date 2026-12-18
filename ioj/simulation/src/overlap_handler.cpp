#include "ioj/sim/overlap_handler.h"

#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_type.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ioj::sim {
void OverlapHandler::handle(collision::EntityEntityOverlaps::CompactConstView const entity_overlaps,
                            std::span<EntityId const> const static_entities,
                            DamageQueue& events) const {
    SANDBOX_PROFILE_SCOPE("OverlapHandler::handle");

    auto const first_entities{entity_overlaps.first_entities()};
    auto const second_entities{entity_overlaps.second_entities()};
    auto const damageable = [](EntityId id) { return is_damageable(id.entity_type()); };
    auto const recipient_count{first_entities.size() + second_entities.size() +
                               static_entities.size()};
    if (recipient_count > events.remaining_capacity()) {
        auto const damage_count{std::ranges::count_if(first_entities, damageable) +
                                std::ranges::count_if(second_entities, damageable) +
                                std::ranges::count_if(static_entities, damageable)};
        events.reserve_additional(static_cast<std::size_t>(damage_count));
    }

    auto const append_damage = [&](EntityId id) {
        if (damageable(id)) {
            events.add(id, damage_per_overlap_detection_, {});
        }
    };

    auto const entity_pair_count{entity_overlaps.num()};
    for (std::uint32_t index{}; index < entity_pair_count; ++index) {
        append_damage(first_entities[index]);
        append_damage(second_entities[index]);
    }

    for (auto const id : static_entities) {
        append_damage(id);
    }
}
}
