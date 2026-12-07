#include <ioj/bridge/level_frame.h>

#include <ioj/levels/entity_archetype.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/presentation/observer_camera.h>
#include <ioj/rotator3d.h>
#include <ioj/sim/beams/energy_beams.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/transform3d.h>

#include <algorithm>
#include <cassert>
#include <string_view>
#include <vector>

namespace ioj::bridge {
namespace {
auto vectors(auto const& view) -> presentation::vectors3f::ConstView {
    return {view.xs(), view.ys(), view.zs()};
}

auto rotations(auto const& view) -> presentation::rotators3f::ConstView {
    return {view.pitches(), view.yaws(), view.rolls()};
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
            events.blasts};
}

auto player_frame(sim::player::Sim const& player, sim::LevelReadAccess const& view)
    -> presentation::PlayerFrame {
    auto const socket{player.get_middle_socket()};
    auto const& physical{player.physical_state()};
    return {.id = player.unique_entity_id,
            .team = player.team,
            .transform = physical.transform,
            .body_transform = player.presentation_state().body_transform,
            .middle_socket = socket,
            .weapon_range = player.laser_effective_range(),
            .status = {player.health(view.entity_tables().health)},
            .flight = {.ship_velocity = physical.velocity,
                       .boost_brake_state = player.controller_state().effective_action,
                       .crosshair_origin = socket.location,
                       .crosshair_direction = socket.forward()}};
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
        .hud = settings.hud,
        .starfield = settings.starfield,
        .health_maximums = {settings.capital_ships.max_health.get().value(),
                            settings.fighters.health.get().value(),
                            settings.turrets.max_health.get().value(),
                            settings.repair_craft.health.get().value()},
        .laser_reserve = settings.laser_projectiles.n_preallocated_instances.get(),
        .observer_deposit_zone_radius =
            options.control_context == levels::ControlContext::Observer &&
                    settings.presentation.debug.show_deposit_collection_zones()
                ? sim::deposit_collection_radius(settings.economy.deposit_collection_radius,
                                                 settings.entity_geometry)
                : 0.,
        .authored_repair_craft_count = static_cast<std::size_t>(
            std::ranges::count(definition.entities(),
                               levels::EntityArchetype::RepairCraft,
                               &levels::EntitySpawnDefinition::archetype))};
    if (auto const& view{options.observer_view}) {
        init.camera =
            Transform3d{.rotation = to_quaternion(view->rotation), .location = view->position};
    } else if (auto const& camera{definition.camera()}) {
        std::vector<Vector3d> positions;
        positions.reserve(camera->target_entity_ids.size());
        for (auto const& id : camera->target_entity_ids) {
            positions.push_back(definition.entity(id).position);
        }
        auto const transform{presentation::make_observer_camera_transform(
            positions, camera->offset_direction, camera->distance)};
        assert(transform);
        init.camera = transform->transform;
    }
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

auto level_frame(sim::LevelSim const& level) -> presentation::LevelFrame {
    auto const view{level.read_access()};
    auto const capitals{view.capitals().get_entities()};
    auto const fighters{view.fighters().entities()};
    auto const turrets{view.turrets().get_entities()};
    auto const repairs{view.repair_craft().get_entities()};
    auto const spinners{view.spinners().get_entities()};
    auto const lasers{view.lasers().get_entities()};
    auto const beams{view.energy_beams().rows().resolve()};
    auto const& health{view.entity_tables().health};
    auto const& spatial{level.spatial_query_manager()};
    auto const bounds{spatial.entity_collision_bounds()};
    using enum sim::EntityType;
    auto const& tables{view.entity_tables()};
    auto const& infrastructure{view.infrastructure()};
    auto batch = [&](sim::EntityType type) -> presentation::InfrastructureBatch {
        return {type,
                infrastructure.ids(type),
                infrastructure.teams(type),
                infrastructure.rows(type),
                vectors(tables.locations.rows(type)),
                tables.orientations.rows(type)};
    };
    presentation::LevelFrame frame{
        .status = {.state = level.state(), .ticks_remaining = level.run_ticks_remaining()},
        .agents = {{{CapitalShip,
                     capitals.entity_ids(),
                     vectors(view.entity_tables().locations.rows(CapitalShip)),
                     vectors(view.entity_tables().velocities.rows(CapitalShip)),
                     health.const_view<CapitalShip>(),
                     capitals.teams()},
                    {Fighter,
                     fighters.entity_ids(),
                     vectors(view.entity_tables().locations.rows(Fighter)),
                     vectors(view.entity_tables().velocities.rows(Fighter)),
                     health.const_view<Fighter>(),
                     fighters.teams()},
                    {Turret,
                     turrets.entity_ids(),
                     vectors(view.entity_tables().locations.rows(Turret)),
                     {},
                     health.const_view<Turret>(),
                     turrets.teams()},
                    {TubeSpinner,
                     spinners.entity_ids(),
                     vectors(view.entity_tables().locations.rows(TubeSpinner)),
                     {},
                     {},
                     {}},
                    {RepairCraft,
                     repairs.entity_ids(),
                     vectors(view.entity_tables().locations.rows(RepairCraft)),
                     vectors(view.entity_tables().velocities.rows(RepairCraft)),
                     health.const_view<RepairCraft>(),
                     repairs.teams()}}},
        .capital_rotations = tables.orientations.rows(CapitalShip),
        .fighter_aim = vectors(fighters.view_aim_directions()),
        .fighter_targets = {fighters.target_ids(), vectors(fighters.view_target_locations())},
        .turret_rotations = tables.orientations.rows(Turret),
        .turret_targets = {turrets.target_ids(), vectors(turrets.view_target_locations())},
        .spinner_rotations = tables.orientations.rows(TubeSpinner),
        .repair_craft_rotations = tables.orientations.rows(RepairCraft),
        .infrastructure = {},
        .beams = {vectors(beams.view_starts()),
                  vectors(beams.view_visible_ends()),
                  beams.styles(),
                  beams.teams(),
                  beams.radii(),
                  beams.visible()},
        .lasers = {vectors(lasers.view_locations()),
                   rotations(lasers.view_rotations()),
                   lasers.sources(),
                   lasers.initial_lifetimes(),
                   lasers.spawn_times()},
        .entity_bounds = bounds_view(bounds),
        .collision_chunks = spatial.collision_chunks(),
        .entity_counts = view.entity_ledger().count_alive_per_team_and_type(),
        .events = frame_events(view.frame_events())};

    std::ranges::transform(
        sim::entity_type_infrastructure_values, frame.infrastructure.begin(), batch);
    if (auto const* player{view.player()}) {
        frame.player = player_frame(*player, view);
    }
    return frame;
}
}
