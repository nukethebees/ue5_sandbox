#include <ioj/bridge/level_frame.h>

#include <ioj/column_math.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_sim.h>

#include <sandbox/profiling/scope.h>

#include <cstdint>
#include <string_view>

namespace ioj::bridge {
namespace {
auto vectors(auto const& view) -> presentation::vectors3f::ConstView {
    return {view.xs(), view.ys(), view.zs()};
}

auto rotations(auto const& view) -> presentation::quaternion4fs::ConstView {
    return {view.xs(), view.ys(), view.zs(), view.ws()};
}

auto bounds_view(auto const& view) -> presentation::world_aabbs::ConstView {
    return {vectors(view.min_points()), vectors(view.max_points())};
}

auto instance_changes(sim::EntityFrameChanges const& events) -> presentation::InstanceChanges {
    auto const view{events.view()};
    return {view.kinds(), view.ids(), view.locations(), view.rotations(), view.teams()};
}

auto frame_events(sim::SimulationFrameEvents const& events) -> presentation::FrameEvents {
    auto const deaths{events.deaths.view()};
    auto const impacts{events.laser_impacts.view()};
    return {
        events.base_tick,
        events.ticks,
        events.player,
        deaths.victims(),
        deaths.locations(),
        {vectors(impacts.locations()), vectors(impacts.emission_directions()), impacts.sources()},
        instance_changes(events.capital_changes),
        instance_changes(events.turret_changes),
        events.explosions};
}

auto player_frame(sim::player::Sim const& player, sim::EntityTables const& tables, Team team)
    -> presentation::PlayerFrame {
    auto const& state{player.presentation_state()};
    constexpr auto type{sim::EntityType::PlayerShip};
    auto const alive{player.is_alive(tables)};
    auto const orientations{tables.orientations(type)};
    auto const transform{alive ? Transform3f{Quaternion4f{orientations.xs()[0],
                                                          orientations.ys()[0],
                                                          orientations.zs()[0],
                                                          orientations.ws()[0]},
                                             vector_at(tables.locations(type), 0),
                                             state.spawn_scale}
                               : state.final_transform};
    return {.team = team,
            .transform = transform,
            .body_transform = state.body_transform,
            .middle_socket = player.middle_socket * state.body_transform * transform,
            .weapon_range = player.laser_effective_range(),
            .health = player.health(tables),
            .velocity =
                alive ? vector_at(tables.motion(type).velocities(), 0) : state.final_velocity,
            .boost_brake_state = player.controller_state().effective_action};
}
}

auto make_level_presentation_setup(levels::LevelDefinition const& definition,
                                   std::string_view source_path,
                                   levels::LaunchOptions const& options)
    -> presentation::LevelPresentationSetup {
    auto const& settings{definition.settings()};
    presentation::LevelPresentationSetup init{
        .source_path = source_path,
        .control_context = options.control_context,
        .presentation_mode = options.presentation_mode,
        .presentation = settings.presentation,
        .starfield = settings.starfield,
        .health_maximums = {settings.capital_ships.max_health.get().value(),
                            settings.fighters.health.get().value(),
                            settings.turrets.max_health.get().value()},
        .laser_reserve = settings.laser_projectiles.n_preallocated_instances.get()};
    return init;
}

auto level_init(presentation::LevelPresentationSetup const& setup, sim::LevelSim const& level)
    -> presentation::LevelInit {
    auto const& spatial{level.spatial_query_manager()};
    return {setup, spatial.grid_spec(), spatial.entity_type_radii()};
}

LevelFrameStorage::LevelFrameStorage(settings::EntityLimits const& limits)
    : capitals{static_cast<std::uint32_t>(limits.capital_ships.get()), 0}
    , fighters{static_cast<std::uint32_t>(limits.fighters.get()), 0}
    , turrets{static_cast<std::uint32_t>(limits.turrets.get()), 0}
    , fighter_aim{static_cast<std::uint32_t>(limits.fighters.get()), 0}
    , missile_directions{static_cast<std::uint32_t>(limits.missiles.get()), 0} {}

auto level_frame(sim::LevelSim const& level, LevelFrameStorage& storage)
    -> presentation::LevelFrame {
    SANDBOX_PROFILE_SCOPE("bridge::level_frame");
    auto const view{level.read_access()};
    auto const lasers{view.lasers().instances()};
    auto const& tables{view.entity_tables()};
    using enum sim::EntityType;
    auto const gather_team_agent{[&](sim::EntityType type, TeamAgentDisplayRows& rows) {
        auto const ids{tables.ids(type)};
        auto const healths{tables.healths().values(type)};
        auto const teams{tables.teams().values(type)};
        auto const count{static_cast<std::uint32_t>(ids.size())};
        rows.reset();
        rows.reserve(count);
        auto const output{rows.unchecked_add_uninitialised(count)};
        auto const output_healths{output.healths()};
        auto const output_teams{output.teams()};
        for (std::size_t i{}; i < count; ++i) {
            auto const index{ids[i].index()};
            output_healths[i] = healths[index];
            output_teams[i] = teams[index];
        }
    }};
    gather_team_agent(CapitalShip, storage.capitals);
    gather_team_agent(Fighter, storage.fighters);
    gather_team_agent(Turret, storage.turrets);
    auto const directions{[&](sim::EntityType type, Vectors3f& result) {
        auto const orientation{tables.orientations(type)};
        auto const count{orientation.size()};
        auto const orientation_xs{orientation.xs()};
        auto const orientation_ys{orientation.ys()};
        auto const orientation_zs{orientation.zs()};
        auto const orientation_ws{orientation.ws()};
        result.reset();
        result.reserve(count);
        auto const output{result.unchecked_add_uninitialised(count)};
        for (std::uint32_t i{}; i < count; ++i) {
            set_vector(output,
                       i,
                       rotate_vector(Quaternion4f{orientation_xs[i],
                                                  orientation_ys[i],
                                                  orientation_zs[i],
                                                  orientation_ws[i]},
                                     Vector3f{1.f, 0.f, 0.f}));
        }
    }};
    directions(Fighter, storage.fighter_aim);
    directions(Missile, storage.missile_directions);
    auto const bounds{level.spatial_query_manager().entity_collision_bounds()};
    auto const& display{storage};
    presentation::LevelFrame frame{.status = {
                                       .state = level.state(),
                                   },
                                   .agents = {{{CapitalShip,
                                                tables.ids(CapitalShip),
                                                vectors(tables.locations(CapitalShip)),
                                                {},
                                                display.capitals.view().healths(),
                                                display.capitals.view().teams()},
                                               {Fighter,
                                                tables.ids(Fighter),
                                                vectors(tables.locations(Fighter)),
                                                vectors(tables.motion(Fighter).velocities()),
                                                display.fighters.view().healths(),
                                                display.fighters.view().teams()},
                                               {Turret,
                                                tables.ids(Turret),
                                                vectors(tables.locations(Turret)),
                                                {},
                                                display.turrets.view().healths(),
                                                display.turrets.view().teams()}}},
                                   .capital_rotations = rotations(tables.orientations(CapitalShip)),
                                   .fighter_aim = vectors(display.fighter_aim.view()),
                                   .turret_rotations = rotations(tables.orientations(Turret)),
                                   .lasers = {vectors(lasers.locations()),
                                              rotations(lasers.rotations()),
                                              lasers.sources(),
                                              lasers.initial_lifetimes(),
                                              lasers.spawn_times()},
                                   .missile_locations = vectors(tables.locations(Missile)),
                                   .mine_locations = vectors(tables.locations(Mine)),
                                   .missile_directions = vectors(display.missile_directions.view()),
                                   .entity_bounds = bounds_view(bounds),
                                   .entity_counts =
                                       view.entity_ledger().count_alive_per_team_and_type(),
                                   .events = frame_events(view.frame_events())};
    if (auto const* player{view.player()}) {
        frame.player = player_frame(*player, tables, tables.teams()[player->unique_entity_id]);
    }
    return frame;
}
}
