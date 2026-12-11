#pragma once

#include <ioj/sim/sim_tick.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
struct DamageResolution;
class Economy;
class EntityLedger;
struct EntityTables;
struct EntityDeathInfo;
struct EntityFrameChanges;
struct SimClock;
struct SpatialQueryManager;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::beams {
class Sim;
class EnergyBeams;
struct WeaponContact;
}

namespace ioj::sim::turrets {
struct ThinkingInputs {
    EntityTables const& tables;
    SimClock const& clock;
    SpatialQueryManager const& spatial_query_manager;
    lasers::Sim& laser_simulation;
    beams::Sim& beam_simulation;
    FrameMemoryResource& scratch_resource;
    Economy const& economy;
};

struct ResolutionInputs {
    EntityTables& tables;
    DamageResolution const& damage;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    EntityDeathInfo& entity_death_info;
    std::span<beams::WeaponContact const> beam_results;
    double tick_rate;
    FrameMemoryResource& scratch;
};

struct ResolutionCommitInputs {
    EntityTables& tables;
    EntityFrameChanges& changes;
    SimClock const& clock;
    std::pmr::vector<std::uint32_t>& local_indices_to_remove;
    beams::EnergyBeams& energy_beams;
};
} // namespace ioj::sim::turrets
