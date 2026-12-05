#pragma once

#include <ioj/frame_array.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_id.h>

#include <memory_resource>

namespace ioj::sim::beams {
struct FireRequest {
    EntityId source;
    EntityId target;
    Vector3f muzzle;
    Vector3f aim;
    Team team;
    float radius;
    float damage_per_second;
};

struct FireResult {
    EntityId source;
    // Invalid when the emitter loses contact with its target.
    EntityId hit;
    Vector3f impact_position;
};

struct Commands {
    explicit Commands(std::pmr::memory_resource& memory)
        : reset_emitters{&memory}
        , fire_requests{&memory} {}

    FrameArray<EntityId> reset_emitters;
    FrameArray<FireRequest> fire_requests;
};
}
