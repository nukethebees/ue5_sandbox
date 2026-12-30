#pragma once

#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/health_changes.h>
#include <ioj/sim/sim_tick.h>

#include <cstdint>

namespace ioj::sim {
struct EntityDeathInfo;
class EntityLedger;
struct EntityTables;
class ExplosionSystem;
class Missiles;

using HealthChangeCount = std::uint32_t;

struct HealthChangeBatch {
    HealthChanges& changes;
    HealthChangeCount first;
};

class HealthManager {
  public:
    using Removals = EnumArray<FrameArray<EntityId>, EntityType>;

    void add_change(EntityId recipient, Health::value_type delta, EntityId instigator) noexcept;
    // Finish populating and trimming the batch before the next insertion or resolution.
    auto append_uninitialised(HealthChangeCount count) noexcept -> HealthChangeBatch;
    void resolve_changes(EntityTables& tables,
                         EntityLedger& ledger,
                         Missiles const& missiles,
                         ExplosionSystem& explosions,
                         SimTick tick,
                         EntityDeathInfo& deaths,
                         Removals& removals);

  private:
    HealthChanges changes_;
};
} // namespace ioj::sim
