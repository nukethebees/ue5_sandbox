#pragma once

#include "ioj/sim/lasers/laser_sim_config.h"
#include "ioj/sim/lasers/phase_inputs.h"
#include "ioj/sim/lasers/sim.h"

namespace ioj::sim::lasers {
class InitialisationInterface {
  private:
    InitialisationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void initialise(LaserSimConfig const& config) { simulation_.initialise(config); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class PreparationInterface {
  private:
    PreparationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void commit_spawns(PreparationInputs const inputs) { simulation_.commit_spawns(inputs); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ActionInterface {
  private:
    ActionInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void simulate(ActionInputs const inputs) { simulation_.simulate(inputs); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ResolutionCommitInterface {
  private:
    ResolutionCommitInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void cleanup_instances(ResolutionCommitInputs const inputs) {
        simulation_.cleanup_instances(inputs);
    }

    void finish_action() { simulation_.finish_action(); }

    friend sim::LevelSim;
    Sim& simulation_;
};
} // namespace ioj::sim::lasers
