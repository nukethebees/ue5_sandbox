#pragma once

#include <ioj/memory/memory_resource.h>
#include <ioj/sim/entities/entity_id.h>

#include <span>

namespace ioj::sim {
class ConditionManager;
class EntityLedger;
class LevelEventManager;
}

namespace ioj::sim::tasks {
struct ExecutorTable;

struct TaskAllocationContext {
    EntityLedger const& ledger;
    LevelEventManager const& events;
    ConditionManager const& conditions;
    std::span<EntityId const> entities;
    ExecutorTable& executors;
    memory::MemoryResource& scratch_resource;
};
}
