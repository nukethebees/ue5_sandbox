#pragma once

#include <ioj/sim/entities/entity_id.h>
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
struct EntityTables;
struct LaserHitDetails;
struct SimClock;
struct SpatialQueryManager;
}

namespace ioj::sim::lasers {

using LaserIndex = std::uint32_t;

struct PreparationInputs {
    SimClock const& clock;
};

struct ActionInputs {
    LaserHitDetails& impacts;
    float dt;
    DamageQueue& damage_queue;
    SpatialQueryManager const& spatial_query_manager;
    EntityTables const& tables;
    EntityId player_id;
    FrameMemoryResource& scratch_resource;
    std::pmr::vector<LaserIndex>& pending_removals;
};

struct ResolutionCommitInputs {
    std::pmr::vector<LaserIndex>& pending_removals;
    SimClock const& clock;
};
} // namespace ioj::sim::lasers
