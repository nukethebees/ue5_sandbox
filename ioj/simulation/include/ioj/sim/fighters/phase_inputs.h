#pragma once

#include <ioj/frame_array.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/vectors3f.h>

#include <memory_resource>
#include <span>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
class EntityLedger;
struct EntityTables;
struct SimClock;
struct SpatialQueryManager;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::tasks {
class TaskManager;
}

namespace ioj::sim::fighters {
struct PreparationInputs {
    EntityTables& entity_tables;
    SimClock const& clock;
    EntityLedger& ledger;
    tasks::TaskManager& task_manager;
};

struct ThinkingInputs {
    EntityTables& entity_tables;
    std::span<Team const> teams;
    vectors3f::ConstView locations;
    SimClock const& clock;
    tasks::TaskManager& task_manager;
    float collision_radius;
    SpatialQueryManager const& spatial_query_manager;
    FrameMemoryResource& scratch_resource;
    FrameArray<EntityId>& pending_fire_ids;
};

struct ActionInputs {
    lasers::Sim& laser_simulation;
    std::span<EntityId const> pending_fire_ids;
    EntityTables const& entity_tables;
    std::span<Team const> teams;
};

struct ResolutionCommitInputs {
    EntityTables& entity_tables;
    std::span<Team const> teams;
    SimClock const& clock;
    std::pmr::vector<EntityId>& removals;
};
} // namespace ioj::sim::fighters
