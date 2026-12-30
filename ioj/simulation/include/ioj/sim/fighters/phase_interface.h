#pragma once

#include "ioj/sim/fighters/fighter_sim_config.h"
#include "ioj/sim/fighters/phase_inputs.h"
#include "ioj/sim/fighters/sim.h"
#include "ioj/sim/time/sim_clock.h"

namespace ioj::sim::fighters {
class InitialisationInterface {
  private:
    InitialisationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void initialise(FighterSimConfig const& config,
                    float fire_point_distance,
                    SimClock const& clock) {
        simulation_.initialise(config, fire_point_distance, clock);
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

class ActionInterface {
  private:
    ActionInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void emit_fire_commands(ActionInputs const inputs) { simulation_.emit_fire_commands(inputs); }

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
} // namespace ioj::sim::fighters
