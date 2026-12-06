#pragma once
#include <ioj/sim/entities/entity_lookup_table.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/vectors3f.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
struct DamageResolution;
struct EntityDeathInfo;
}
namespace ioj::sim {
void sort_removal_indices(std::pmr::vector<std::uint32_t>& local_indices_to_remove);

// Consume recipients validated by DamageQueue::prepare while the published rows remain stable.
// Earlier events in this batch may already have killed a recipient.
void resolve_damage_events(DamageResolution const& damage,
                           EntityType type,
                           Health maximum,
                           EntityLookupTable const& lookup,
                           vectors3f::ConstView locations,
                           HealthView healths,
                           std::pmr::vector<std::uint32_t>& local_indices_to_remove,
                           EntityDeathInfo& entity_death_info);

}
