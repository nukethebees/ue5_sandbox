#pragma once

#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/ordnance/missile_launch.h>

#include <memory_resource>
#include <span>

namespace ioj::sim {
class ConditionManager;
class LevelEventManager;
struct SpatialQueryManager;
}

namespace ioj::sim::tasks {
struct ExecutorTable;

struct TaskAllocationContext {
    LevelReadAccess level;
    SpatialQueryManager const& spatial;
    LevelEventManager const& events;
    ConditionManager const& conditions;
    std::span<EntityId const> entities;
    ExecutorTable& executors;
    std::pmr::memory_resource& scratch_resource;
    std::span<ordnance::ReadyPlatform const> ready_platforms;
};
}
