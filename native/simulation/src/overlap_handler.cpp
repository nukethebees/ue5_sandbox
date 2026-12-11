#include "ioj/sim/overlap_handler.h"

#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_type.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ioj::sim {
void OverlapHandler::handle(collision::DetectedOverlapsView const overlaps,
                            DamageQueue& events) const {
    SANDBOX_PROFILE_SCOPE("OverlapHandler::handle");
    overlaps.entity_static_overlaps.validate();

    auto const first_entities{overlaps.entity_entity_overlaps.first_entities()};
    auto const second_entities{overlaps.entity_entity_overlaps.second_entities()};
    auto const static_entities{overlaps.entity_static_overlaps.entities()};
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

    auto const entity_pair_count{overlaps.entity_entity_overlaps.num()};
    for (std::uint32_t index{}; index < entity_pair_count; ++index) {
        if (first_entities[index].entity_type() == EntityType::Missile ||
            second_entities[index].entity_type() == EntityType::Missile) {
            continue;
        }
        if (second_entities[index].entity_type() != EntityType::RepairCraft) {
            append_damage(first_entities[index]);
        }
        if (first_entities[index].entity_type() != EntityType::RepairCraft) {
            append_damage(second_entities[index]);
        }
    }

    for (auto const id : static_entities) {
        if (id.entity_type() != EntityType::Missile) {
            append_damage(id);
        }
    }
}
}
