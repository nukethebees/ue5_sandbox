#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/sim/collision/entity_overlaps.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health_type.h>

#include <span>

namespace ioj::sim {
class DamageQueue;

struct OverlapHandler {
    explicit OverlapHandler(Positive<Health::value_type> damage_per_overlap_detection) noexcept
        : damage_per_overlap_detection_{damage_per_overlap_detection} {}

    void handle(collision::EntityEntityOverlaps::CompactConstView entity_overlaps,
                std::span<EntityId const> static_entities,
                DamageQueue& events) const;
  private:
    Health::value_type damage_per_overlap_detection_{};
};
}
