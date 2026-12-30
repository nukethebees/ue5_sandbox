#pragma once

#include "ioj/settings/simulation_constraints.h"
#include "ioj/sim/capital_ships/phase_inputs.h"
#include "ioj/sim/capital_ships/sim.h"

namespace ioj::sim::capital_ships {
class InitialisationInterface {
  private:
    InitialisationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void initialise(settings::PositiveHealth max_health) { simulation_.initialise(max_health); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ResolutionCommitInterface {
  private:
    ResolutionCommitInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void remove_entities(ResolutionCommitInputs const inputs) {
        simulation_.remove_entities(inputs);
    }

    void finish_action() { simulation_.finish_action(); }

    friend sim::LevelSim;
    Sim& simulation_;
};
} // namespace ioj::sim::capital_ships
