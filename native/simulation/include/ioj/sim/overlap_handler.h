#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/sim/collision/collision_events.h>
#include <ioj/sim/collision/overlap_response_config.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/health_type.h>

#include <cstdint>
#include <memory_resource>

namespace ioj::sim {
class DamageQueue;

struct OverlapHandler {
    explicit OverlapHandler(
        Positive<Health::value_type> damage_per_overlap_detection,
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource()) noexcept;

    void handle(collision::DetectedOverlapsView overlaps, DamageQueue& events);
  private:
    void append_damage(EntityId id);

    Health::value_type damage_per_overlap_detection_{};
    DirectDamageEvents damage_events_;
};
}
