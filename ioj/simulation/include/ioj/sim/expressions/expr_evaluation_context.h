#pragma once

#include <ioj/sim/entities/entity_tables.h>

#include <memory_resource>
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
    std::pmr::memory_resource& scratch;
};
}
