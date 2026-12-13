#pragma once

#include <ioj/sim/mine_entities.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
using MineIndex = std::uint32_t;
class DamageQueue;
class EntityLedger;
class ExplosionSystem;
struct EntityDeathInfo;
struct EntityTables;

// Stationary damageable entities that trigger exactly once.
class Mines {
  public:
    explicit Mines(std::pmr::memory_resource& memory)
        : entities_{memory} {}
    void
        initialise(std::span<Vector3f const> positions, EntityLedger& ledger, EntityTables& tables);

    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 ExplosionSystem& blasts,
                 EntityDeathInfo& deaths,
                 std::pmr::vector<MineIndex>& removals);
    void commit_removals(EntityTables& tables,
                         std::span<MineIndex const> removals,
                         std::pmr::memory_resource& scratch);
    auto entities() const { return entities_.const_view(); }

  private:
    void publish(EntityTables& tables) const;
    MineEntities entities_;
};
}
