#pragma once

#include "ioj/sim/time/sim_clock.h"
#include "ioj/sim/turrets/phase_inputs.h"
#include "ioj/sim/turrets/sim.h"
#include "ioj/sim/turrets/turret_sim_config.h"

namespace ioj::sim::turrets {
class InitialisationInterface {
  private:
    InitialisationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void initialise(TurretSimConfig const& config,
                    Vector3f fire_point_offset,
                    SimClock const& clock) {
        simulation_.initialise(config, fire_point_offset, clock);
    }

    friend sim::LevelSim;
    Sim& simulation_;
};

class PreparationInterface {
  private:
    PreparationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void prepare_tick() { simulation_.prepare_tick(); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ThinkingInterface {
  private:
    ThinkingInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void think(ThinkingInputs const inputs) { simulation_.think(inputs); }

    void generate_fire_commands(ThinkingInputs const inputs) {
        simulation_.generate_fire_commands(inputs);
    }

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
} // namespace ioj::sim::turrets
