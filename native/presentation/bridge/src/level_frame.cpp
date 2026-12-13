#include <ioj/bridge/level_frame.h>

#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/rotator_math.h>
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
    return {view.kinds(), view.indices(), view.locations(), view.rotations(), view.teams()};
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

auto player_frame(sim::player::Sim const& player) -> presentation::PlayerFrame {
    auto const& physical{player.physical_state()};
    return {.team = player.team,
            .transform = physical.transform,
            .body_transform = player.presentation_state().body_transform,
            .middle_socket = player.get_middle_socket(),
            .weapon_range = player.laser_effective_range(),
            .health = player.health(),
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
    auto const missiles{level.missiles()};
    auto const mines{level.mines()};
    auto const& tables{view.entity_tables()};
    auto const& shared{tables.shared};
    auto const stationary{shared.stationary.const_view().view_locations().resolve()};
    auto const fixed{shared.fixed.const_view().view_orientations().resolve()};
    auto const motion{shared.motion.const_view()};
    auto const positions{motion.view_locations().resolve()};
    auto const velocities{motion.view_velocities().resolve()};
    auto const turning{shared.turning.const_view().view_current().resolve()};

    auto const gather_hulls{[&](sim::EntityType type, auto ids, auto values, auto position) {
        auto const count{static_cast<std::uint32_t>(ids.size())};
        auto const teams{tables.teams(type)};
        auto const health{tables.health_view(type)};
        auto const points{values.view_locations().resolve()};
        auto const colours{values.teams()};
        auto const healths{values.healths()};
        for (std::uint32_t i{}; i < count; ++i) {
            auto const id{ids[i]};
            points.set(i, position(i, id.index()));
            colours[i] = teams[id.index()];
            healths[i] = health.health(id);
        }
    }};
    auto const gather_static{
        [&](sim::EntityType type, auto entities, auto lookup, StaticDisplayRows& rows) {
            rows.reset();
            rows.add_uninitialised(entities.num());
            auto const output{rows.view().view_rotations().resolve()};
            auto const location_rows{lookup.stationary()};
            auto const orientation_rows{lookup.fixed()};
            gather_hulls(type, entities.entity_ids(), rows.view(), [&](auto i, auto slot) {
                output.set(i, fixed[orientation_rows[slot].index()]);
                return stationary[location_rows[slot].index()];
            });
        }};
    gather_static(sim::EntityType::CapitalShip,
                  capitals,
                  shared.capital_ship_lookup.const_view(),
                  storage.capitals);
    gather_static(
        sim::EntityType::Turret, turrets, shared.turret_lookup.const_view(), storage.turrets);
    storage.fighters.reset();
    storage.fighters.add_uninitialised(fighters.num());
    auto const speeds{storage.fighters.view().view_velocities().resolve()};
    auto const aim{storage.fighters.view().view_aim().resolve()};
    auto const fighter_motion{shared.fighter_lookup.const_view().motion()};
    auto const fighter_turning{shared.fighter_lookup.const_view().turning()};
    auto const forward{Vector3f{1.f, 0.f, 0.f}};
    gather_hulls(sim::EntityType::Fighter,
                 fighters.entity_ids(),
                 storage.fighters.view(),
                 [&](auto i, auto slot) {
                     auto const row{fighter_motion[slot].index()};
                     speeds.set(i, velocities[row]);
                     aim.set(i, rotate_vector(turning[fighter_turning[slot].index()], forward));
                     return positions[row];
                 });
    auto const mine_count{mines.num()};
    storage.mines.set_num(mine_count);
    auto const mine_locations{storage.mines.view().resolve()};
    auto const mine_rows{shared.mine_lookup.const_view().stationary()};
    auto const mine_ids{mines.entity_ids()};
    for (std::uint32_t i{}; i < mine_count; ++i) {
        mine_locations.set(i, stationary[mine_rows[mine_ids[i].index()].index()]);
    }
    auto const missile_count{missiles.num()};
    storage.missiles.set_num(missile_count);
    auto const missile_locations{storage.missiles.view().view_locations().resolve()};
    auto const directions{storage.missiles.view().view_directions().resolve()};
    auto const missile_motion{shared.missile_lookup.const_view().motion()};
    auto const missile_fixed{shared.missile_lookup.const_view().fixed()};
    auto const missile_ids{missiles.entity_ids()};
    for (std::uint32_t i{}; i < missile_count; ++i) {
        auto const slot{missile_ids[i].index()};
        missile_locations.set(i, positions[missile_motion[slot].index()]);
        directions.set(i, rotate_vector(fixed[missile_fixed[slot].index()], forward));
    }
    auto const bounds{level.spatial_query_manager().entity_collision_bounds()};
    using enum sim::EntityType;
    presentation::LevelFrame frame{
        .status = {.state = level.state(), .ticks_remaining = level.run_ticks_remaining()},
        .agents = {{{CapitalShip,
                     capitals.entity_ids(),
                     vectors(storage.capitals.const_view().view_locations()),
                     {},
                     storage.capitals.const_view().healths(),
                     storage.capitals.const_view().teams()},
                    {Fighter,
                     fighters.entity_ids(),
                     vectors(storage.fighters.const_view().view_locations()),
                     vectors(storage.fighters.const_view().view_velocities()),
                     storage.fighters.const_view().healths(),
                     storage.fighters.const_view().teams()},
                    {Turret,
                     turrets.entity_ids(),
                     vectors(storage.turrets.const_view().view_locations()),
                     {},
                     storage.turrets.const_view().healths(),
                     storage.turrets.const_view().teams()}}},
        .capital_rotations = rotations(storage.capitals.const_view().view_rotations()),
        .fighter_aim = vectors(storage.fighters.const_view().view_aim()),
        .fighter_targets = {fighters.target_ids(), vectors(fighters.view_target_locations())},
        .turret_rotations = rotations(storage.turrets.const_view().view_rotations()),
        .turret_targets = {turrets.target_ids(), vectors(turrets.view_target_locations())},
        .lasers = {vectors(lasers.view_locations()),
                   rotations(lasers.view_rotations()),
                   lasers.sources(),
                   lasers.initial_lifetimes(),
                   lasers.spawn_times()},
        .missile_locations = vectors(storage.missiles.const_view().view_locations()),
        .mine_locations = vectors(storage.mines.const_view()),
        .missile_directions = vectors(storage.missiles.const_view().view_directions()),
        .entity_bounds = bounds_view(bounds),
        .entity_counts = view.entity_ledger().count_alive_per_team_and_type(),
        .events = frame_events(view.frame_events())};
    if (auto const* player{view.player()}) {
        frame.player = player_frame(*player);
    }
    return frame;
}
}
