#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/team.h>
#include <ioj/presentation/agent_display_batch.h>
#include <ioj/presentation/column_views.h>
#include <ioj/presentation/player_flight_hud_data.h>
#include <ioj/presentation/player_status_hud_data.h>
#include <ioj/sim/beams/beam_types.h>
#include <ioj/sim/entities/entity_frame_change.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/infrastructure/entity.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/levels/frame_event_counts.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/ordnance/blast_event.h>
#include <ioj/sim/player/player_event_kind.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/transform3d.h>
#include <ioj/vector.h>

#include <array>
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

struct BeamView {
    vectors3f::ConstView starts;
    vectors3f::ConstView ends;
    std::span<sim::beams::BeamStyle const> styles;
    std::span<Team const> teams;
    std::span<float const> radii;
    std::span<std::uint8_t const> visible;
};

struct InstanceChanges {
    std::span<sim::EntityFrameChangeKind const> kinds;
    std::span<std::uint32_t const> indices;
    std::span<Vector3f const> locations;
    std::span<Rotator3f const> rotations;
    std::span<Team const> teams;
};

struct InfrastructureBatch {
    sim::EntityType type;
    std::span<sim::EntityId const> ids;
    std::span<Team const> teams;
    std::span<sim::InfrastructureEntity const> rows;
    vectors3f::ConstView locations;
    QuaternionColumns orientations;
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
    std::span<sim::ordnance::BlastEvent const> blasts;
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
    auto const& spinners() const { return agents[3]; }
    auto const& repair_craft() const { return agents[4]; }

    LevelStatus status;
    std::array<AgentDisplayBatch, 5> agents;
    QuaternionColumns capital_rotations;
    vectors3f::ConstView fighter_aim;
    TargetView fighter_targets;
    QuaternionColumns turret_rotations;
    TargetView turret_targets;
    QuaternionColumns spinner_rotations;
    QuaternionColumns repair_craft_rotations;
    std::array<InfrastructureBatch, sim::entity_type_infrastructure_values.size()> infrastructure;
    BeamView beams;
    LaserView lasers;
    world_aabbs::ConstView entity_bounds;
    sim::collision::CollisionChunkView collision_chunks;
    sim::EntityCounts const& entity_counts;
    std::optional<PlayerFrame> player{};
    FrameEvents events;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
