#pragma once
#include <ioj/settings/ordnance.h>
#include <ioj/sim/missile_entities.h>
#include <ioj/sim/missile_launch_requests.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
using MissileIndex = std::uint32_t;
namespace collision {
struct EntityEntityOverlaps;
}
class ExplosionSystem;
struct EntityTables;
class EntityLedger;
class DamageQueue;
struct EntityDeathInfo;
struct ExplosionEvent;
struct SimClock;

// Advances unguided projectiles independently of their launchers.
class Missiles {
  public:
    explicit Missiles(std::pmr::memory_resource& memory)
        : entities_{memory}
        , launches_{memory} {}
    void initialise(settings::Missiles config, SimClock const& clock);
    void commit_launches(EntityLedger& ledger, EntityTables& tables);
    void request_launch(Vector3f origin, Vector3f direction, EntityId instigator) {
        launches_.add(origin, direction, instigator);
    }
    void finish_motion(EntityTables const& tables);
    void filter_launch_contacts(EntityTables const& tables, collision::EntityEntityOverlaps& pairs);
    void expire(DamageQueue& damage);
    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 ExplosionSystem& blasts,
                 EntityDeathInfo& deaths,
                 std::pmr::vector<ExplosionEvent>& effects,
                 std::pmr::vector<MissileIndex>& removals);
    void commit_removals(EntityTables& tables,
                         std::span<MissileIndex const> removals,
                         std::pmr::memory_resource& scratch);
    auto entities() const { return entities_.const_view(); }

  private:
    float speed_{};
    MissileEntities entities_;

    MissileLaunchRequests launches_;
    std::uint64_t lifetime_{};
};
}
