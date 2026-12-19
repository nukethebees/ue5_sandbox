#pragma once

#include <ioj/sim/entities/entity_id.h>

#include <memory_resource>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
struct EntityTables;
struct EntityFrameChanges;
struct SimClock;
struct SpatialQueryManager;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::turrets {
struct ThinkingInputs {
    EntityTables const& tables;
    SimClock const& clock;
    SpatialQueryManager const& spatial_query_manager;
    lasers::Sim& laser_simulation;
    FrameMemoryResource& scratch_resource;
};

struct ResolutionCommitInputs {
    EntityTables& tables;
    EntityFrameChanges& changes;
    SimClock const& clock;
    std::pmr::vector<EntityId>& removals;
};
} // namespace ioj::sim::turrets
