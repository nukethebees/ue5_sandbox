#pragma once

#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/levels/explosion_event.h>
#include <ioj/sim/levels/frame_event_counts.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/vector_views.h>

#include <optional>
#include <span>

namespace ioj::presentation {
struct PlayerHudData {
    sim::ShipHealth health;
    RigidTransform3f aim_socket;
};

struct FrameEvents {
    sim::SimTick base_tick;
    std::span<sim::FrameEventCounts const> ticks;
    std::span<sim::EntityId const> victims;
    std::span<Vector3f const> death_locations;
    Vec3fView<true> impact_locations;
    Vec3fView<true> impact_emission_directions;
    std::span<sim::LaserSource const> impact_sources;
    std::span<sim::ExplosionEvent const> explosions{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// All borrowed columns expire on return from the presentation call.
struct LevelFrame {
    sim::EntityCounts const& entity_counts;
    std::optional<PlayerHudData> player{};
    FrameEvents events;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
