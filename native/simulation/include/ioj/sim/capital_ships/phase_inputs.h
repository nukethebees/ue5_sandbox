#pragma once

#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/sim_tick.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
class DamageQueue;
class EntityLedger;
struct EntityTables;
struct EntityDeathInfo;
struct EntityFrameChanges;
struct SimClock;
}

namespace ioj::sim::capital_ships {
struct ResolutionInputs {
    EntityTables& tables;
    DamageQueue const& damage_queue;
    std::pmr::vector<EntityId>& removals;
    EntityDeathInfo& entity_death_info;
};

struct ResolutionCommitInputs {
    EntityTables& tables;
    EntityFrameChanges& changes;
    SimClock const& clock;
    std::pmr::vector<EntityId>& removals;
    std::pmr::memory_resource& scratch;
};
} // namespace ioj::sim::capital_ships
