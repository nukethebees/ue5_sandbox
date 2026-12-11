#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/beams/energy_beams.h>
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
struct WeaponContact {
    EntityId source;
    EntityId hit;
};

class Sim {
  public:
    explicit Sim(std::pmr::memory_resource& memory);

    auto energy() -> EnergyBeams& { return energy_; }
    auto energy() const -> EnergyBeams const& { return energy_; }
    void reset_emitter(EntityId source);
    void simulate(SpatialQueryManager const& spatial,
                  double tick_rate,
                  DamageQueue& damage,
                  FrameMemoryResource& scratch);
    auto results() const -> std::span<WeaponContact const> { return results_; }
  private:
    EnergyBeams energy_;
    std::pmr::vector<WeaponContact> results_;
    EnumArray<std::pmr::vector<double>, EntityType> remainders_;
};
}
