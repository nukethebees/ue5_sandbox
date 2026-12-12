#pragma once

#include <ioj/sim/mine_entities.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class DamageQueue;
class EntityLedger;
class Explosions;
struct EntityDeathInfo;
struct EntityTables;

class Mines {
  public:
    explicit Mines(std::pmr::memory_resource& memory)
        : entities_{memory}
        , removals_{&memory} {}
    void
        initialise(std::span<Vector3f const> positions, EntityLedger& ledger, EntityTables& tables);
    void publish(EntityTables& tables) const;
    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 Explosions& blasts,
                 EntityDeathInfo& deaths);
    void commit_removals(EntityTables& tables);
    auto entities() const { return entities_.const_view(); }

  private:
    MineEntities entities_;
    std::pmr::vector<std::uint32_t> removals_;
};
}
