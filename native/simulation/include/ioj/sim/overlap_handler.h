#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/sim/collision/collision_events.h>
#include <ioj/sim/collision/overlap_response_config.h>
#include <ioj/sim/entities/health_type.h>

namespace ioj::sim {
class DamageQueue;

struct OverlapHandler {
    explicit OverlapHandler(Positive<Health::value_type> damage_per_overlap_detection) noexcept
        : damage_per_overlap_detection_{damage_per_overlap_detection} {}

    void handle(collision::DetectedOverlapsView overlaps, DamageQueue& events) const;
  private:
    Health::value_type damage_per_overlap_detection_{};
};
}
