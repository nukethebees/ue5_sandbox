#pragma once

#include <ioj/memory/memory_resource.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/sim_tick.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
class HealthManager;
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
    HealthManager& health_manager;
    SpatialQueryManager const& spatial_query_manager;
    EntityTables const& tables;
    memory::MemoryResource& scratch_resource;
    std::pmr::vector<LaserIndex>& pending_removals;
};

struct ResolutionCommitInputs {
    std::pmr::vector<LaserIndex>& pending_removals;
    SimClock const& clock;
};
} // namespace ioj::sim::lasers
