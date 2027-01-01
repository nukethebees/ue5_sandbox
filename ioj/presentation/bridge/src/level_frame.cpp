#include <ioj/bridge/level_frame.h>

#include <ioj/profiling/scope.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/simulation_frame_events.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/vector_projections.h>

namespace ioj::bridge {
namespace {
auto frame_events(sim::SimulationFrameEvents const& events) -> presentation::FrameEvents {
    auto const& deaths{events.deaths};
    auto const& impacts{events.laser_impacts};
    return {
        .base_tick = events.base_tick,
        .ticks = events.ticks,
        .victims = {deaths.victims(), deaths.size()},
        .death_locations = {deaths.locations(), deaths.size()},
        .impact_locations = sim::locations(impacts),
        .impact_emission_directions = sim::emission_directions(impacts),
        .impact_sources = {impacts.sources(), impacts.size()},
        .explosions = events.explosions,
    };
}
}

auto level_frame(sim::LevelSim const& level) -> presentation::LevelFrame {
    IOJ_PROFILE_SCOPE("bridge::level_frame");
    presentation::LevelFrame frame{
        .entity_counts = level.entity_ledger().count_alive_per_team_and_type(),
        .events = frame_events(level.frame_events()),
    };

    auto const& tables{level.entity_tables()};
    if (auto const* player{level.player_ship_simulation()}; player && player->is_alive(tables)) {
        constexpr auto type{sim::EntityType::PlayerShip};
        RigidTransform3f const transform{tables.orientations(type)[0], tables.locations(type)[0]};
        frame.player.emplace(player->health(tables),
                             player->middle_socket() * player->body_transform() * transform);
    }

    return frame;
}
}
