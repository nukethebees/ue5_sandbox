#pragma once

#include <ioj/gfx/explosion_packets.h>
#include <ioj/presentation/agent_display_batch.h>
#include <ioj/presentation/column_views.h>
#include <ioj/presentation/hud_changes.h>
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
#include <ioj/transform3f.h>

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
    Transform3f transform;
    Transform3f body_transform;
    Transform3f middle_socket;
    float weapon_range;
    sim::ShipHealth health;
    Vector3f velocity;
    sim::player::BoostBrakeState boost_brake_state;
};

struct PlayerHudData {
    sim::ShipHealth health;
    Transform3f aim_socket;
};

struct HudFrameView {
    sim::EntityCounts const* counts{};
    PlayerHudData const* player{};
    HudChanges changes{};
};

struct TargetView {
    std::span<sim::EntityId const> ids;
    vectors3f::ConstView locations;
};

struct LaserView {
    vectors3f::ConstView locations;
    quaternion4fs::ConstView rotations;
    std::span<sim::LaserSource const> sources;
    std::span<float const> initial_lifetimes;
    std::span<float const> spawn_times;
};

struct InstanceChanges {
    std::span<sim::EntityFrameChangeKind const> kinds;
    std::span<std::uint32_t const> indices;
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
    laser_hit_details::ConstView impacts;
    InstanceChanges capital_changes;
    InstanceChanges turret_changes;
    std::span<sim::ExplosionEvent const> explosions{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelStatus {
    sim::LevelState state{};
    std::optional<sim::SimTick::value_type> ticks_remaining{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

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
    quaternion4fs::ConstView capital_rotations;
    vectors3f::ConstView fighter_aim;
    TargetView fighter_targets;
    quaternion4fs::ConstView turret_rotations;
    TargetView turret_targets;
    LaserView lasers;
    vectors3f::ConstView missile_locations{};
    vectors3f::ConstView mine_locations{};
    vectors3f::ConstView missile_directions{};
    world_aabbs::ConstView entity_bounds;
    sim::EntityCounts const& entity_counts;
    std::optional<PlayerFrame> player{};
    FrameEvents events;
    ExplosionFrameView explosions{};
    SparkFrameView sparks{};
    HudFrameView hud{};
    ObserverCamera const* camera{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
