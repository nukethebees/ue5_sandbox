#pragma once

#include <ioj/sim/entities/entity_id.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim {
struct EntityTables;
struct EntityFrameChanges;
struct SimClock;
}

namespace ioj::sim::capital_ships {
struct ResolutionCommitInputs {
    EntityTables& tables;
    EntityFrameChanges& changes;
    SimClock const& clock;
    std::pmr::vector<EntityId>& removals;
};
} // namespace ioj::sim::capital_ships
