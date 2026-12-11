#pragma once

#include <ioj/sim/collision/collision_events.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/ordnance/blast_event.h>
#include <ioj/sim/ordnance/missile_launch.h>
#include <ioj/sim/ordnance/settings.h>
#include <ioj/vector.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
class DamageQueue;
struct EntityTables;
struct SpatialQueryManager;
}

namespace ioj::sim::ordnance {
class Sim {
  public:
    Sim(Settings settings, std::pmr::memory_resource& memory)
        : settings_{settings}
        , missiles_{&memory}
        , detonation_requests_{&memory}
        , contacts_{&memory}
        , pending_{&memory} {}

    auto missile_active(EntityId missile) const -> bool;
    auto guidance_target(EntityId missile) const -> EntityId {
        return missile_active(missile) ? missiles_[missile.index()].target : EntityId{};
    }
    void request_detonation(EntityId missile);
    void launch_missile(EntityId missile, MissileLaunch const& launch);
    void guide_missiles(std::span<EntityId const> ids,
                        float dt,
                        SpatialQueryManager const& spatial,
                        EntityTables& tables,
                        DamageQueue& damage,
                        FrameMemoryResource& scratch);
    void collect_missile_deaths(EntityDeathInfo::CompactConstView deaths);
    void collect_contacts(collision::DetectedOverlapsView overlaps);
    void resolve_blasts(SpatialQueryManager const& spatial,
                        EntityTables const& tables,
                        DamageQueue& damage,
                        std::pmr::vector<BlastEvent>& events,
                        std::pmr::vector<EntityId>& detonated_mines,
                        FrameMemoryResource& scratch);
  private:
    void detonate_missile(EntityId missile, Vector3f location);

    struct Detonation {
        BlastEvent event;
        EntityId instigator;
        std::int32_t damage{};
    };

    struct MineContact {
        EntityId mine;
        EntityId instigator;
    };

    struct MissileFlight {
        EntityId launcher;
        EntityId target;
        Vector3f unguided_velocity{};
        double remaining{};
    };

    Settings settings_;
    std::pmr::vector<MissileFlight> missiles_;
    std::pmr::vector<EntityId> detonation_requests_;
    std::pmr::vector<MineContact> contacts_;
    std::pmr::vector<Detonation> pending_;
};
}
