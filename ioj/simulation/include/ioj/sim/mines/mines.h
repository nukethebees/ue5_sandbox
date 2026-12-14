#pragma once

#include <ioj/sim/entities/entity_id.h>
#include <ioj/vector.h>

#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class DamageQueue;
class EntityLedger;
class ExplosionSystem;
struct EntityDeathInfo;
struct EntityTables;

// Stationary damageable entities that trigger exactly once.
class Mines {
  public:
    explicit Mines(std::pmr::memory_resource& memory)
        : entity_ids_{&memory} {}
    void
        initialise(std::span<Vector3f const> positions, EntityLedger& ledger, EntityTables& tables);

    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 ExplosionSystem& blasts,
                 EntityDeathInfo& deaths,
                 std::pmr::vector<EntityId>& removals);
    void commit_removals(EntityTables& tables,
                         std::span<EntityId const> removals,
                         std::pmr::memory_resource& scratch);
    auto entity_ids() const -> std::span<EntityId const> { return entity_ids_; }

  private:
    std::pmr::vector<EntityId> entity_ids_;
};
}
