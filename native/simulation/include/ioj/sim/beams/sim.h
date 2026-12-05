#pragma once

#include <ioj/enum_array.h>
#include <ioj/levels/team.h>
#include <ioj/sim/beam_segment.h>
#include <ioj/sim/entities/entity_id.h>

#include <memory_resource>
#include <span>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
class DamageQueue;
struct SpatialQueryManager;
}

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

class Sim {
  public:
    explicit Sim(std::pmr::memory_resource& memory);

    void submit(FireRequest request);
    void reset_emitter(EntityId source);
    void simulate(SpatialQueryManager const& spatial,
                  double tick_rate,
                  DamageQueue& damage,
                  FrameMemoryResource& scratch);
    auto segments() const -> std::span<BeamSegment const> { return segments_; }
    auto results() const -> std::span<FireResult const> { return results_; }
  private:
    std::pmr::vector<FireRequest> requests_;
    std::pmr::vector<BeamSegment> segments_;
    std::pmr::vector<FireResult> results_;
    EnumArray<std::pmr::vector<double>, EntityType> remainders_;
};
}
