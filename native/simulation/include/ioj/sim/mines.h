#pragma once
#include <ioj/settings/ordnance.h>
#include <ioj/sim/mine_entities.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class DamageQueue;
class EntityLedger;
class ExplosionQueue;
struct EntityDeathInfo;
struct EntityTables;

class Mines {
  public:
    explicit Mines(std::pmr::memory_resource& memory)
        : entities_{memory}
        , removals_{&memory} {}
    void initialise(settings::Mines config,
                    std::span<Vector3f const> positions,
                    EntityLedger& ledger,
                    EntityTables& tables);
    void publish(EntityTables& tables) const;
    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 ExplosionQueue& blasts,
                 EntityDeathInfo& deaths);
    void commit_removals(EntityTables& tables);
    auto entities() const { return entities_.const_view(); }

  private:
    settings::Mines config_{};
    MineEntities entities_;
    std::pmr::vector<std::uint32_t> removals_;
};
}
