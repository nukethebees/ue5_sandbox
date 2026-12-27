#pragma once

#include <ioj/gfx/explosion_frame_view.h>
#include <ioj/presentation/agent_display_batch.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_frame_change.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/levels/explosion_event.h>
#include <ioj/sim/levels/frame_event_counts.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/player/player_event_kind.h>
#include <ioj/sim/player/space_ship_common.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/vector_views.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ioj::presentation {
struct SparkBurst;
struct ObserverCamera;

struct SparkFrameView {
    std::span<SparkBurst const> bursts;
    float effect_time{};
    std::int64_t dropped_bursts{};
};

struct PlayerFrame {
    Team team;
    RigidTransform3f transform;
    RigidTransform3f body_transform;
    RigidTransform3f middle_socket;
    float weapon_range;
    sim::ShipHealth health;
    Vector3f velocity;
    sim::player::BoostBrakeState boost_brake_state;
};

struct PlayerHudData {
    sim::ShipHealth health;
    RigidTransform3f aim_socket;
};

struct LaserView {
    Vec3fView<true> locations;
    Quat4fView<true> rotations;
    std::span<sim::LaserSource const> sources;
    std::span<float const> initial_lifetimes;
    std::span<float const> spawn_times;
};

struct InstanceChanges {
    std::span<sim::EntityFrameChangeKind const> kinds;
    std::span<sim::EntityId const> ids;
    std::span<Vector3f const> locations;
    std::span<Quaternion4f const> rotations;
    std::span<Team const> teams;
};

struct FrameEvents {
    sim::SimTick base_tick;
    std::span<sim::FrameEventCounts const> ticks;
    std::span<sim::player::PlayerEventKind const> player;
    std::span<sim::EntityId const> victims;
    std::span<Vector3f const> death_locations;
    Vec3fView<true> impact_locations;
    Vec3fView<true> impact_emission_directions;
    std::span<sim::LaserSource const> impact_sources;
    InstanceChanges capital_changes;
    InstanceChanges turret_changes;
    std::span<sim::ExplosionEvent const> explosions{};
};

struct LevelStatus {
    sim::LevelState state{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// All borrowed columns expire on return from the presentation call.
struct LevelFrame {
    auto const& capitals() const { return agents[0]; }
    auto const& fighters() const { return agents[1]; }
    auto const& turrets() const { return agents[2]; }

    LevelStatus status;
    std::array<AgentDisplayBatch, 3> agents;
    Quat4fView<true> capital_rotations;
    Vec3fView<true> fighter_aim;
    Quat4fView<true> turret_rotations;
    LaserView lasers;
    Vec3fView<true> missile_locations{};
    Vec3fView<true> mine_locations{};
    Vec3fView<true> missile_directions{};
    Vec3fView<true> entity_min_points;
    Vec3fView<true> entity_max_points;
    sim::EntityCounts const& entity_counts;
    std::optional<PlayerFrame> player{};
    FrameEvents events;
    ExplosionFrameView explosions{};
    SparkFrameView sparks{};
    ObserverCamera const* camera{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
