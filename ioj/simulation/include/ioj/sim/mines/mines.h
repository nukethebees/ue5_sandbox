#pragma once
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_row_lookup.h>
#include <ioj/vector.h>
#include <ioj/virtual_array.h>

#include <span>

namespace ioj::sim {
class EntityLedger;
struct EntityTables;

// Stationary damageable entities that trigger exactly once.
class Mines {
  public:
    void
        initialise(std::span<Vector3f const> positions, EntityLedger& ledger, EntityTables& tables);

    void commit_removals(EntityTables& tables, std::span<EntityId const> removals) noexcept;
    auto entity_ids() const noexcept -> std::span<EntityId const> { return entity_ids_; }

  private:
    VirtualArray<EntityId> entity_ids_;
    EntityRowLookup local_rows_;
};
}
