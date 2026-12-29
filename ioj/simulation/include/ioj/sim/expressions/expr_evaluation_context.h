#pragma once

#include <ioj/memory/memory_resource.h>
#include <ioj/sim/entities/entity_tables.h>

#include <span>

namespace ioj::sim {
struct EntityId;
class EntityLedger;
class Timers;

struct ExprEvaluationContext {
    EntityLedger const& ledger;
    Timers const& timers;
    std::span<EntityId const> entities;
    EntityTables const& tables;
    memory::MemoryResource& scratch;
};
}
