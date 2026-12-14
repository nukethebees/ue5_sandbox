#include <ioj/bridge/level_frame.h>

#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/level_sim.h>

#include <sandbox/profiling/scope.h>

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
    return {vectors(view.view_min_points()), vectors(view.view_max_points())};
}

auto instance_changes(sim::EntityFrameChanges const& events) -> presentation::InstanceChanges {
    auto const view{events.const_view().resolve()};
    return {view.kinds(), view.ids(), view.locations(), view.rotations(), view.teams()};
}

auto frame_events(sim::SimulationFrameEvents const& events) -> presentation::FrameEvents {
    auto const deaths{events.deaths.const_view().resolve()};
    auto const impacts{events.laser_impacts.const_view().resolve()};
    return {events.base_tick,
            events.ticks,
            events.player,
            deaths.victims(),
            deaths.locations(),
            {vectors(impacts.view_locations()),
             vectors(impacts.view_emission_directions()),
             impacts.sources()},
            instance_changes(events.capital_changes),
            instance_changes(events.turret_changes),
            events.explosions};
}

auto player_frame(sim::player::Sim const& player, sim::EntityTables const& tables, Team team)
    -> presentation::PlayerFrame {
    auto const& physical{player.physical_state()};
    return {.team = team,
            .transform = physical.transform,
            .body_transform = player.presentation_state().body_transform,
            .middle_socket = player.get_middle_socket(),
            .weapon_range = player.laser_effective_range(),
            .health = player.health(tables),
            .velocity = physical.velocity,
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
    return {setup,
            spatial.grid_spec(),
            spatial.entity_type_radii(),
            bounds_view(spatial.static_collision_bounds())};
}

auto level_frame(sim::LevelSim const& level, LevelFrameStorage& storage)
    -> presentation::LevelFrame {
    SANDBOX_PROFILE_SCOPE("bridge::level_frame");
    auto const view{level.read_access()};
    auto const capitals{view.capitals().get_entities()};
    auto const fighters{view.fighters().entities()};
    auto const turrets{view.turrets().get_entities()};
    auto const lasers{view.lasers().get_entities()};
    auto const& tables{view.entity_tables()};
    using enum sim::EntityType;
    auto const healths{tables.healths()};
    auto const teams{tables.teams()};
    auto const gather_team_agent{
        [&](std::span<sim::EntityId const> ids, TeamAgentDisplayRows& rows) {
            rows.set_num(static_cast<std::uint32_t>(ids.size()));
            auto const output_healths{rows.healths()};
            auto const output_teams{rows.teams()};
            auto const count{ids.size()};
            for (std::size_t i{}; i < count; ++i) {
                auto const index{sim::team_agent_index(ids[i])};
                output_healths[i] = healths[index];
                output_teams[i] = teams[index];
            }
        }};
    gather_team_agent(capitals.entity_ids(), storage.capitals);
    gather_team_agent(fighters.entity_ids(), storage.fighters);
    gather_team_agent(turrets.entity_ids(), storage.turrets);
    auto const directions{[&](sim::EntityType type, Vectors3f& result) {
        auto const orientation{tables.orientations(type)};
        auto const count{orientation.num()};
        result.set_num(count);
        auto const output{result.view().resolve()};
        for (std::uint32_t i{}; i < count; ++i) {
            output.set(i, rotate_vector(orientation[i], Vector3f{1.f, 0.f, 0.f}));
        }
    }};
    directions(Fighter, storage.fighter_aim);
    directions(Missile, storage.missile_directions);
    auto const bounds{level.spatial_query_manager().entity_collision_bounds()};
    presentation::LevelFrame frame{
        .status = {.state = level.state(), .ticks_remaining = level.run_ticks_remaining()},
        .agents = {{{CapitalShip,
                     capitals.entity_ids(),
                     vectors(tables.locations(CapitalShip)),
                     {},
                     storage.capitals.const_view().healths(),
                     storage.capitals.const_view().teams()},
                    {Fighter,
                     fighters.entity_ids(),
                     vectors(tables.locations(Fighter)),
                     vectors(tables.motion(Fighter).view_velocities()),
                     storage.fighters.const_view().healths(),
                     storage.fighters.const_view().teams()},
                    {Turret,
                     turrets.entity_ids(),
                     vectors(tables.locations(Turret)),
                     {},
                     storage.turrets.const_view().healths(),
                     storage.turrets.const_view().teams()}}},
        .capital_rotations = rotations(tables.orientations(CapitalShip)),
        .fighter_aim = vectors(storage.fighter_aim.const_view()),
        .fighter_targets = {fighters.target_ids(), vectors(fighters.view_target_locations())},
        .turret_rotations = rotations(tables.orientations(Turret)),
        .turret_targets = {turrets.target_ids(), vectors(turrets.view_target_locations())},
        .lasers = {vectors(lasers.view_locations()),
                   rotations(lasers.view_rotations()),
                   lasers.sources(),
                   lasers.initial_lifetimes(),
                   lasers.spawn_times()},
        .missile_locations = vectors(tables.locations(Missile)),
        .mine_locations = vectors(tables.locations(Mine)),
        .missile_directions = vectors(storage.missile_directions.const_view()),
        .entity_bounds = bounds_view(bounds),
        .entity_counts = view.entity_ledger().count_alive_per_team_and_type(),
        .events = frame_events(view.frame_events())};
    if (auto const* player{view.player()}) {
        frame.player =
            player_frame(*player, tables, teams[sim::team_agent_index(player->unique_entity_id)]);
    }
    return frame;
}
}
