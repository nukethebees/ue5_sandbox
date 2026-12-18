#pragma once
#include "simulation_fixture.h"

namespace ioj::sim::tests {
class WorldlessSimulationTest {
  public:
    using time_type = LevelSim::time_type;
    explicit WorldlessSimulationTest(LevelSimInitData data);
    auto simulation() -> LevelSim& { return simulation_; }
    auto ledger() const -> EntityLedger const& { return simulation_.entity_ledger(); }
    auto advance(time_type dt) -> bool;
  private:
    LevelSim simulation_;
};
}
