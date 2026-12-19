#pragma once

#include "ioj/sim/entities/entity_frame_changes.h"
#include "ioj/sim/levels/level_spawn_tables.h"
#include "ioj/sim/levels/spawn_context.h"
#include "ioj/sim/turrets/sim.h"

#include <span>

namespace ioj::sim::turrets {
class SpawnInterface {
  private:
    SpawnInterface(Sim& new_target)
        : simulation_{new_target} {}

    std::span<ioj::sim::EntityId const>
        register_turrets(LevelTurretSpawnEvents::CompactConstView const spawns,
                         SpawnContext const context,
                         EntityFrameChanges& changes) {
        return simulation_.register_turrets(spawns, context, changes);
    }

    friend sim::LevelSpawnManager;
    Sim& simulation_;
};
} // namespace ioj::sim::turrets
