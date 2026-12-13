#pragma once
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/vectors3f.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
struct EntityDeathInfo;
}
namespace ioj::sim {

// Consume recipients validated by DamageQueue::prepare while the published rows remain stable.
// Earlier events in this batch may already have killed a recipient.
void resolve_damage_events(DirectDamageEvents::CompactConstView damage_events,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& entity_death_info);

}
