#pragma once

#include <ioj/sim/collision/collision_grid_spec.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/sim_tick.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
struct DamageResolution;
class EntityLedger;
struct EntityTables;
struct EntityDeathInfo;
struct EntityFrameChanges;
struct SimClock;
}

namespace ioj::sim::collision {
struct EntityAABBs;
}

namespace ioj::sim::tasks {
class CapitalCohesion;
}

namespace ioj::sim::capital_ships {
struct ActionInputs {
    float dt;
    EntityTables& tables;
    EntityFrameChanges& changes;
    std::pmr::vector<EntityId>& overlap_candidates;
    tasks::CapitalCohesion const& cohesion;
    collision::EntityAABBs const& local_bounds;
    collision::CollisionGridSpec grid;
};

struct ResolutionInputs {
    EntityTables& tables;
    DamageResolution const& damage;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    EntityDeathInfo& entity_death_info;
};

struct ResolutionCommitInputs {
    EntityTables& tables;
    EntityFrameChanges& changes;
    SimClock const& clock;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
};
} // namespace ioj::sim::capital_ships
