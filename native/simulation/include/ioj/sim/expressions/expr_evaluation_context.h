#pragma once

#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_tables.h>

#include <span>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
struct EntityId;
class EntityLedger;
class Timers;

struct ExprEvaluationContext {
    EntityLedger const& ledger;
    Timers const& timers;
    std::span<EntityId const> entities;
    EntityAccess access;
    FrameMemoryResource& scratch;
};
}
