#include <ioj/bridge/level_frame.h>

#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_projections.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_views.h>

#include <sandbox/profiling/scope.h>

#include <cstdint>
#include <string_view>

namespace ioj::bridge {
namespace {
auto instance_changes(sim::EntityFrameChanges const& events) -> presentation::InstanceChanges {
    auto const count{events.size()};
    return {
        {events.kinds(), count},
        {events.ids(), count},
        {events.locations(), count},
        {events.rotations(), count},
        {events.teams(), count},
    };
}

auto frame_events(sim::SimulationFrameEvents const& events) -> presentation::FrameEvents {
    auto const& deaths{events.deaths};
    auto const& impacts{events.laser_impacts};
    return {
        .base_tick = events.base_tick,
        .ticks = events.ticks,
        .player = events.player,
        .victims = {deaths.victims(), deaths.size()},
        .death_locations = {deaths.locations(), deaths.size()},
        .impact_locations = sim::locations(impacts),
        .impact_emission_directions = sim::emission_directions(impacts),
        .impact_sources = {impacts.sources(), impacts.size()},
        .capital_changes = instance_changes(events.capital_changes),
        .turret_changes = instance_changes(events.turret_changes),
        .explosions = events.explosions,
    };
}

auto player_frame(sim::player::Sim const& player, sim::EntityTables const& tables, Team team)
    -> presentation::PlayerFrame {
    auto const& state{player.presentation_state()};
    constexpr auto type{sim::EntityType::PlayerShip};
    auto const alive{player.is_alive(tables)};
    auto const orientations{tables.orientations(type)};
    auto const transform{
        alive ? Transform3f{orientations[0], tables.locations(type)[0], state.spawn_scale}
              : state.final_transform};
    return {.team = team,
            .transform = transform,
            .body_transform = state.body_transform,
            .middle_socket = player.middle_socket * state.body_transform * transform,
            .weapon_range = player.laser_effective_range(),
            .health = player.health(tables),
            .velocity = alive ? sim::velocities(tables.motion(type))[0] : state.final_velocity,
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
    : capitals{static_cast<std::uint32_t>(limits.capital_ships.get())}
    , fighters{static_cast<std::uint32_t>(limits.fighters.get())}
    , turrets{static_cast<std::uint32_t>(limits.turrets.get())}
    , fighter_aim{static_cast<std::uint32_t>(limits.fighters.get())}
    , missile_directions{static_cast<std::uint32_t>(limits.missiles.get())} {}

auto level_frame(sim::LevelSim const& level, LevelFrameStorage& storage)
    -> presentation::LevelFrame {
    SANDBOX_PROFILE_SCOPE("bridge::level_frame");
    auto const view{level.read_access()};
    auto const& lasers{view.lasers().instances()};
    auto const& tables{view.entity_tables()};
    using enum sim::EntityType;
    auto const gather_team_agent{
        [&](sim::EntityType type,
            TeamAgentDisplayRows& rows,
            Vec3fView<true> velocities = {}) -> presentation::AgentDisplayBatch {
            auto const ids{tables.ids(type)};
            auto const healths{tables.healths().values(type)};
            auto const teams{tables.teams().values(type)};
            auto const count{static_cast<std::uint32_t>(ids.size())};
            rows.reset();
            rows.reserve(count);
            auto const first{rows.unchecked_add_uninitialised(count)};
            auto const output_healths{rows.healths(first)};
            auto const output_teams{rows.teams(first)};
            for (std::size_t i{}; i < count; ++i) {
                auto const index{ids[i].index()};
                output_healths[i] = healths[index];
                output_teams[i] = teams[index];
            }

            return {
                .type = type,
                .ids = ids,
                .locations = tables.locations(type),
                .velocities = velocities,
                .healths = {output_healths, count},
                .teams = {output_teams, count},
            };
        }};
    auto const capitals{gather_team_agent(CapitalShip, storage.capitals)};
    auto const fighters{
        gather_team_agent(Fighter, storage.fighters, sim::velocities(tables.motion(Fighter)))};
    auto const turrets{gather_team_agent(Turret, storage.turrets)};

    auto const directions{[&](sim::EntityType type, Vectors3f& result) {
        auto const orientation{tables.orientations(type)};
        auto const count{orientation.size()};
        result.reset();
        result.reserve(count);
        auto const first{result.unchecked_add_uninitialised(count)};
        auto const output{vectors(result).slice(first, count)};
        for (std::uint32_t i{}; i < count; ++i) {
            output.set(i, rotate_vector(orientation[i], Vector3f{1.f, 0.f, 0.f}));
        }
    }};
    directions(Fighter, storage.fighter_aim);
    directions(Missile, storage.missile_directions);

    auto const& bounds{level.spatial_query_manager().entity_collision_bounds()};
    auto const& display{storage};
    presentation::LevelFrame frame{
        .status = {.state = level.state()},
        .agents = {capitals, fighters, turrets},
        .capital_rotations = tables.orientations(CapitalShip),
        .fighter_aim = vectors(display.fighter_aim),
        .turret_rotations = tables.orientations(Turret),
        .lasers = {
            .locations = sim::locations(lasers),
            .rotations = sim::rotations(lasers),
            .sources = {lasers.sources(), lasers.size()},
            .initial_lifetimes = {lasers.initial_lifetimes(), lasers.size()},
            .spawn_times = {lasers.spawn_times(), lasers.size()},
        },
        .missile_locations = tables.locations(Missile),
        .mine_locations = tables.locations(Mine),
        .missile_directions = vectors(display.missile_directions),
        .entity_min_points = sim::min_points(bounds),
        .entity_max_points = sim::max_points(bounds),
        .entity_counts = view.entity_ledger().count_alive_per_team_and_type(),
        .events = frame_events(view.frame_events()),
    };
    if (auto const* player{view.player()}) {
        frame.player = player_frame(*player, tables, tables.teams()[player->unique_entity_id]);
    }
    return frame;
}
}
