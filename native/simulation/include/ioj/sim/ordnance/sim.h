#pragma once

#include <ioj/sim/collision/collision_events.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/ordnance/blast_event.h>
#include <ioj/sim/ordnance/settings.h>
#include <ioj/transform3d.h>

#include <memory_resource>
#include <optional>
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
        , contacts_{&memory}
        , pending_{&memory} {}

    void press_bomb(EntityId player, Transform3d const& muzzle, Vector3f inherited_velocity);
    auto bomb_location() const -> std::optional<Vector3f>;
    void simulate_bomb(float dt, SpatialQueryManager const& spatial, FrameMemoryResource& scratch);
    void collect_contacts(collision::DetectedOverlapsView overlaps);
    void resolve_blasts(SpatialQueryManager const& spatial,
                        EntityTables const& tables,
                        DamageQueue& damage,
                        std::pmr::vector<BlastEvent>& events,
                        std::pmr::vector<EntityId>& detonated_mines,
                        FrameMemoryResource& scratch);
  private:
    void detonate_bomb();

    struct Bomb {
        EntityId owner;
        Vector3f location;
        Vector3f velocity;
        double remaining{};
    };

    struct Detonation {
        BlastEvent event;
        EntityId instigator;
    };

    Settings settings_;
    Bomb bomb_{};
    std::pmr::vector<EntityId> contacts_;
    std::pmr::vector<Detonation> pending_;
};
}
