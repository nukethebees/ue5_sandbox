#pragma once

#include "ioj/sim/player/fire_requests.h"
#include "ioj/sim/player/phase_inputs.h"
#include "ioj/sim/player/player_events.h"
#include "ioj/sim/player/player_input_frame.h"
#include "ioj/sim/player/sim.h"

namespace ioj::sim {
struct LevelSim;
}

namespace ioj::sim::player {
class InitialisationInterface {
  private:
    InitialisationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void initialise(PlayerSpawnData const& spawn, EntityLedger& ledger, EntityTables& tables) {
        simulation_.initialise(spawn, ledger, tables);
    }

    friend sim::LevelSim;
    Sim& simulation_;
};

class PreparationInterface {
  private:
    PreparationInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void prepare_tick(float const dt) { simulation_.prepare_tick(dt); }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ThinkingInterface {
  private:
    ThinkingInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    auto think(float const dt,
               EntityTables const& tables,
               PlayerInputFrame const input,
               PlayerEvents& events) -> FireRequests {
        return simulation_.think(dt, tables, input, events);
    }

    friend sim::LevelSim;
    Sim& simulation_;
};

class ActionInterface {
  private:
    ActionInterface(Sim& new_target) noexcept
        : simulation_{new_target} {}

    void apply_movement(ActionInputs const inputs) { simulation_.apply_movement(inputs); }

    friend sim::LevelSim;
    Sim& simulation_;
};
} // namespace ioj::sim::player
