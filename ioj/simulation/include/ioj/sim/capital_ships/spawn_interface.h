#pragma once

#include "ioj/sim/capital_ships/sim.h"
#include "ioj/sim/entities/entity_frame_changes.h"
#include "ioj/sim/levels/level_spawn_tables.h"
#include "ioj/sim/levels/spawn_context.h"

#include <span>

namespace ioj::sim::capital_ships {
class SpawnInterface {
  private:
    SpawnInterface(Sim& new_target)
        : simulation_{new_target} {}

    std::span<ioj::sim::EntityId const>
        register_ships(LevelCapitalSpawnEvents::CompactConstView const spawns,
                       SpawnContext const context,
                       EntityFrameChanges& changes) {
        return simulation_.register_ships(spawns, context, changes);
    }

    friend sim::LevelSpawnManager;
    Sim& simulation_;
};
} // namespace ioj::sim::capital_ships
