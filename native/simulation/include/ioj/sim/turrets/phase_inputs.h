#pragma once

#include <ioj/sim/entities/entity_tables.h>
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
struct SpatialQueryManager;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::turrets {
struct ThinkingInputs {
    EntityAccess access;
    SimClock const& clock;
    SpatialQueryManager const& spatial_query_manager;
    lasers::Sim& laser_simulation;
    FrameMemoryResource& scratch_resource;
};

struct ResolutionInputs {
    EntityTables& tables;
    DamageQueue const& damage_queue;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    EntityDeathInfo& entity_death_info;
};

struct ResolutionCommitInputs {
    EntityTables& tables;
    EntityFrameChanges& changes;
    SimClock const& clock;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    std::pmr::memory_resource& scratch;
};
} // namespace ioj::sim::turrets
