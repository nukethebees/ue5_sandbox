#pragma once
#include <ioj/constrained_numbers.h>
#include <ioj/settings/ordnance.h>
#include <ioj/sim/missiles/missile_entities.h>
#include <ioj/sim/missiles/missile_launch_requests.h>
#include <ioj/sim/tick_count.h>

#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
namespace collision {
struct EntityEntityOverlaps;
}
class ExplosionSystem;
struct EntityTables;
class EntityLedger;
class DamageQueue;
struct EntityDeathInfo;
struct SimClock;

// Advances unguided projectiles independently of their launchers.
class Missiles {
  public:
    Missiles(std::pmr::memory_resource& memory, settings::Missiles config, SimClock const& clock);
    void commit_launches(EntityLedger& ledger, EntityTables& tables);
    void request_launch(Vector3f origin, Vector3f direction, EntityId instigator) {
        launches_.add(origin, direction, instigator);
    }
    void filter_launch_contacts(EntityTables const& tables, collision::EntityEntityOverlaps& pairs);
    void expire(DamageQueue& damage);
    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 ExplosionSystem& blasts,
                 EntityDeathInfo& deaths,
                 std::pmr::vector<EntityId>& removals);
    void commit_removals(EntityTables& tables,
                         std::span<EntityId const> removals,
                         std::pmr::memory_resource& scratch);
    auto entities() const { return entities_.const_view(); }

  private:
    PositiveFinite<float> speed_;
    TickCount lifetime_;
    MissileEntities entities_;
    MissileLaunchRequests launches_;
};
}
