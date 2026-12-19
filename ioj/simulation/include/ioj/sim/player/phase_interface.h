#pragma once

#include "ioj/sim/player/phase_inputs.h"
#include "ioj/sim/player/sim.h"
#include "ioj/sim/time/sim_clock.h"

namespace ioj::sim::player {
class InitialisationInterface {
  private:
    InitialisationInterface(Sim& new_target)
        : simulation_{new_target} {}

    void initialise(PlayerSpawnData const& spawn,
                    EntityLedger& ledger,
                    EntityTables& tables,
                    SimClock const& clock,
                    float missile_cooldown) {
        simulation_.initialise(spawn, ledger, tables, clock, missile_cooldown);
    }

    friend sim::LevelSim;
    Sim& simulation_;
};

class PreparationInterface {
  private:
    PreparationInterface(Sim& new_target)
        : simulation_{new_target} {}

    void prepare_tick(float const dt) { simulation_.prepare_tick(dt); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ThinkingInterface {
  private:
    ThinkingInterface(Sim& new_target)
        : simulation_{new_target} {}

    void think(float const dt, EntityTables const& tables, PlayerEvents& events) {
        simulation_.think(dt, tables, events);
    }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ActionInterface {
  private:
    ActionInterface(Sim& new_target)
        : simulation_{new_target} {}

    void apply_movement(ActionInputs const inputs) { simulation_.apply_movement(inputs); }

    friend sim::LevelSim;
    Sim& simulation_;
};
} // namespace ioj::sim::player
