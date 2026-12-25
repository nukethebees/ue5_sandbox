#pragma once
#include <ioj/column_math.h>
#include <ioj/constrained_numbers.h>
#include <ioj/settings/ordnance.h>
#include <ioj/sim/entities/entity_row_lookup.h>
#include <ioj/sim/missiles/missile_entities.h>
#include <ioj/sim/missiles/missile_launch_requests.h>
#include <ioj/sim/tick_count.h>

#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct EntityTables;
class EntityLedger;
class DamageQueue;
struct SimClock;

// Advances unguided projectiles independently of their launchers.
class Missiles {
  public:
    Missiles(std::pmr::memory_resource& memory,
             std::uint32_t limit,
             settings::Missiles config,
             SimClock const& clock);
    void commit_launches(EntityLedger& ledger, EntityTables& tables);
    void request_launch(Vector3f origin, Vector3f direction, EntityId instigator) {
        launches_.reserve(launches_.size() + 1);
        auto const request{launches_.unchecked_add_uninitialised()};
        set_vector(request.origins(), 0, origin);
        set_vector(request.directions(), 0, direction);
        request.instigator_ids()[0] = instigator;
    }
    void expire(DamageQueue& damage);
    auto launcher_id(EntityId missile) const -> EntityId;
    void commit_removals(EntityTables& tables, std::span<EntityId const> removals);
    auto entities() const -> MissileEntities::View<true> { return entities_.view(); }

  private:
    PositiveFinite<float> speed_;
    TickCount lifetime_;
    MissileEntities entities_;
    EntityRowLookup local_rows_;
    MissileLaunchRequests launches_;
};
}
