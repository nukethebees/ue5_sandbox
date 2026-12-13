#pragma once

#include <ioj/frame_array.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/player/player_spatial_data.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/vectors3f.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
class DamageQueue;
class EntityLedger;
struct EntityDeathInfo;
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
    PlayerSpatialData player;
    vectors3f::ConstView locations;
    SimClock const& clock;
    tasks::TaskManager& task_manager;
    float collision_radius;
    SpatialQueryManager const& spatial_query_manager;
    FrameMemoryResource& scratch_resource;
    FrameArray<std::uint32_t>& pending_fire_indices;
};

struct ActionInputs {
    lasers::Sim& laser_simulation;
    std::span<std::uint32_t const> pending_fire_indices;
    EntityTables const& entity_tables;
};

struct ResolutionInputs {
    EntityTables& entity_tables;
    DamageQueue const& damage_queue;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    EntityDeathInfo& entity_death_info;
};

struct ResolutionCommitInputs {
    EntityTables& entity_tables;
    SimClock const& clock;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    std::pmr::memory_resource& scratch;
};
} // namespace ioj::sim::fighters
