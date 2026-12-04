#pragma once

#include <ioj/kill_count.h>
#include <ioj/presentation/agent_display_batch.h>
#include <ioj/presentation/column_views.h>
#include <ioj/presentation/player_flight_hud_data.h>
#include <ioj/presentation/player_status_hud_data.h>
#include <ioj/presentation/sampled_speed_hud_view.h>
#include <ioj/sim/beam_segment.h>
#include <ioj/sim/entities/entity_frame_change.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/levels/frame_event_counts.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/player/player_event_kind.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/team_array.h>
#include <ioj/transform3d.h>
#include <ioj/vector.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ioj::presentation {
struct PlayerFrame {
    sim::EntityId id;
    Team team;
    Transform3d transform;
    Transform3d body_transform;
    Transform3d middle_socket;
    float weapon_range;
    PlayerStatusHudData status;
    PlayerFlightHudData flight;
    SampledSpeedHudView sampled_speed;
    TeamArray<std::int64_t> kill_values_by_team{};
};

struct TargetView {
    std::span<sim::EntityId const> ids;
    vectors3f::ConstView locations;
};

struct LaserView {
    vectors3f::ConstView locations;
    rotators3f::ConstView rotations;
    std::span<sim::LaserSource const> sources;
    std::span<float const> initial_lifetimes;
    std::span<float const> spawn_times;
};

struct InstanceChanges {
    std::span<sim::EntityFrameChangeKind const> kinds;
    std::span<std::uint32_t const> indices;
    std::span<Vector3f const> locations;
    std::span<Rotator3f const> rotations;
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
};

struct InfluenceGridView {
    std::span<float const> values;
    std::size_t cell_count{};
    Vector<std::int32_t, 3> dimensions;
    Vector3d origin;
    Vector3d cell_size;
    std::uint64_t revision{};
    std::uint32_t out_of_volume_count{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelStatus {
    sim::LevelState state{};
    std::optional<sim::SimTick::value_type> ticks_remaining{};
    double elapsed_seconds{};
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
    auto const& spinners() const { return agents[3]; }
    auto const& repair_craft() const { return agents[4]; }

    LevelStatus status;
    std::array<AgentDisplayBatch, 5> agents;
    rotators3f::ConstView capital_rotations;
    vectors3f::ConstView fighter_aim;
    TargetView fighter_targets;
    rotators3f::ConstView turret_rotations;
    TargetView turret_targets;
    std::span<sim::BeamSegment const> turret_beams;
    std::span<sim::BeamSegment const> repair_beams;
    std::span<float const> spinner_yaws;
    rotators3f::ConstView repair_craft_rotations;
    LaserView lasers;
    world_aabbs::ConstView entity_bounds;
    sim::EntityCounts const& entity_counts;
    std::optional<PlayerFrame> player{};
    FrameEvents events;
    TeamArray<KillCount> kills_by_team{};
    InfluenceGridView influence_grid{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
