#pragma once

#include <ioj/levels/level_metadata.h>
#include <ioj/settings/entity_limits.h>
#include <ioj/settings/geometry_shapes.h>
#include <ioj/settings/ordnance.h>
#include <ioj/settings/tick_settings.h>
#include <ioj/sim/capital_ships/capital_ship_sim_config.h>
#include <ioj/sim/collision/cell_coord.h>
#include <ioj/sim/collision/cell_coord_bounds.h>
#include <ioj/sim/collision/collision_init_data.h>
#include <ioj/sim/expressions/condition_manager.h>
#include <ioj/sim/expressions/timers.h>
#include <ioj/sim/fighters/fighter_sim_config.h>
#include <ioj/sim/lasers/laser_sim_config.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/turrets/turret_sim_config.h>
#include <ioj/team_array.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <vector>

namespace ioj::sim {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelSimInitData {
    LevelSimInitData() = default;
    explicit LevelSimInitData(std::pmr::memory_resource& memory)
        : level_events{memory}
        , conditions{memory}
        , timers{memory}
        , collision{.static_bounds = collision::WorldAabbs{memory}} {}

    settings::EntityLimits entity_limits{};
    settings::TickSettings clock_settings{};

    LaserSimConfig lasers;
    settings::Missiles missiles;
    settings::Mines mines;
    std::vector<Vector3f> mine_positions;
    CapitalShipSimConfig capital_ships;
    std::vector<settings::FighterLaunchPoint> fighter_launch_points;
    std::uint16_t column_launch_count{};
    FighterSimConfig fighters;
    float fighter_fire_point_distance{};
    TurretSimConfig turrets;
    Vector3f turret_fire_point_offset{};

    std::optional<player::PlayerSpawnData> player;
    LevelEntityRef player_entity_ref{};
    TeamCount participating_team_count{};
    LevelEventManager level_events;
    ConditionManager conditions;
    Timers timers;
    levels::LevelMetadata level_metadata;

    CollisionInitData collision;

    std::size_t tick_memory_capacity_bytes{256 * 1024 * 1024};
    std::size_t phase_memory_capacity_bytes{256 * 1024 * 1024};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

}
