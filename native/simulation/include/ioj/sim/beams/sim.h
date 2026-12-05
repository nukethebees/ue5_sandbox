#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/beam_segment.h>
#include <ioj/sim/beams/commands.h>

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
class Sim {
  public:
    explicit Sim(std::pmr::memory_resource& memory);

    void simulate(Commands const& commands,
                  SpatialQueryManager const& spatial,
                  double tick_rate,
                  DamageQueue& damage,
                  FrameMemoryResource& scratch);
    auto segments() const -> std::span<BeamSegment const> { return segments_; }
    auto results() const -> std::span<FireResult const> { return results_; }
  private:
    std::pmr::vector<BeamSegment> segments_;
    std::pmr::vector<FireResult> results_;
    EnumArray<std::pmr::vector<double>, EntityType> remainders_;
};
}
