#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_fixture.h"
#include <ioj/sim/entities/unowned_entity_team.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory_resource>

namespace ioj::sim::tests::ordnance_tests {
auto scenario() -> SimulationScenario {
    SimulationScenario data;
    data.runtime.clock_settings.tick_rate = Frequency::make(8);
    data.runtime.collision.grid_spec = {{64, 64, 8}, {{16.f, 16.f, 64.f}}};
    for (auto const type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_half_extents(type, {{3.f, 3.f, 3.f}});
    }

    data.runtime.ordnance.player_missile_speed = 160.f;
    data.runtime.ordnance.player_missile_lifetime = 2.f;
    data.runtime.ordnance.player_missile_radius = 25.f;
    data.runtime.ordnance.player_missile_damage = 30;
    data.runtime.ordnance.mine_radius = 40.f;
    data.runtime.ordnance.mine_damage = 40;
    player::PlayerSpawnData player;
    player.team = Team::Blue;
    player.config.cruise_speed = NonNegativeFinite<float>::make(0.f);
    player.health = {Health{500}, Health{500}};
    add_player_spawn(data, player);
    return data;
}

void press_missile(LevelSim& simulation) {
    constexpr std::array presses{player::PlayerInputKind::MissilePressed};
    simulation.append_player_input({.events = presses});
}

TEST(Ordnance, SecondPressDetonatesAtCurrentPositionAndDamagesTheFiringShip) {
    auto data{scenario()};
    data.entities.push_back({.id = levels::EntityId{"target"},
                             .archetype = levels::EntityArchetype::PointsFactory,
                             .team = Team::Red,
                             .position = {20., 15., 0.},
                             .health = settings::PositiveHealth{Health{30}}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    press_missile(simulation);
    simulation.advance(dt);
    auto const view{simulation.read_access()};
    auto const ids{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(ids.size(), 1u);
    auto const missile{ids.front()};
    auto const location{view.entity_tables().locations.const_view<EntityType::Missile>()[missile]};
    EXPECT_NEAR(location.x(), 20., .001);
    EXPECT_TRUE(view.ordnance().missile_active(missile));
    EXPECT_TRUE(view.frame_events().blasts.empty());

    press_missile(simulation);
    simulation.advance(dt);
    ASSERT_EQ(view.frame_events().blasts.size(), 1u);
    EXPECT_EQ(view.frame_events().blasts.front().kind, ordnance::BlastKind::PlayerMissile);
    EXPECT_EQ(view.frame_events().blasts.front().location, Vector3f{location});
    EXPECT_FALSE(view.ordnance().missile_active(missile));
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
    auto const player{view.player()->unique_entity_id};
    EXPECT_EQ(view.entity_tables().health.health(player), Health{470});
    auto const kills{view.entity_ledger().combat_kills()};
    ASSERT_EQ(kills.size(), 1u);
    EXPECT_EQ(kills.front().killer, player);
    EXPECT_EQ(kills.front().victim, (EntityId{0, EntityType::PointsFactory}));
    simulation.advance(dt);
    EXPECT_TRUE(view.frame_events().blasts.empty());
}

TEST(Ordnance, PlayerMissileLifetimeExpiresBetweenTickBoundaries) {
    auto data{scenario()};
    data.runtime.ordnance.player_missile_lifetime = 0.2f;
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    press_missile(simulation);
    simulation.advance(2 * simulation.clock().tick_period());
    auto const& events{simulation.read_access().frame_events()};
    ASSERT_EQ(events.ticks.size(), 2u);
    EXPECT_EQ(events.ticks[0].blasts, 0u);
    EXPECT_EQ(events.ticks[1].blasts, 1u);
    ASSERT_EQ(events.blasts.size(), 1u);
    EXPECT_NEAR(events.blasts[0].location.x(), 32.f, 0.001f);
    EXPECT_TRUE(simulation.read_access().infrastructure().ids(EntityType::Missile).empty());
}

TEST(Ordnance, TwoLaunchAndDetonatePressPairsResolveBothMissilesInOneTick) {
    auto data{scenario()};
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    constexpr auto press{player::PlayerInputKind::MissilePressed};
    constexpr std::array presses{press, press, press, press};
    simulation.append_player_input({.events = presses});
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    auto const view{simulation.read_access()};
    EXPECT_EQ(view.entity_ledger().issued_counts()[EntityType::Missile], 2u);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
    ASSERT_EQ(view.frame_events().blasts.size(), 2u);
    for (auto const& blast : view.frame_events().blasts) {
        EXPECT_EQ(blast.kind, ordnance::BlastKind::PlayerMissile);
    }

    simulation.advance(dt);
    EXPECT_TRUE(view.frame_events().blasts.empty());
}

TEST(Ordnance, InterceptedPlayerMissileCreditsItsLauncherForTheBlast) {
    auto data{scenario()};
    data.entities.push_back({.id = levels::EntityId{"interceptor"},
                             .archetype = levels::EntityArchetype::PointsFactory,
                             .team = Team::Red,
                             .position = {40., 15., 0.},
                             .health = settings::PositiveHealth{Health{30}}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    press_missile(simulation);
    simulation.advance(dt);
    auto const view{simulation.read_access()};
    auto const ids{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(ids.size(), 1u);
    auto const missile{ids.front()};
    EntityId const interceptor{0, EntityType::PointsFactory};
    LevelSimTestAccess::damage_queue(simulation)
        .add(missile, view.entity_tables().health.health(missile).value(), interceptor);

    simulation.advance(dt);
    EXPECT_FALSE(view.ordnance().missile_active(missile));
    EXPECT_TRUE(view.frame_events().blasts.empty());
    simulation.advance(2 * dt);
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 1u);
    EXPECT_EQ(blasts.front().kind, ordnance::BlastKind::PlayerMissile);
    EXPECT_NEAR(blasts.front().location.x(), 40.f, .001f);
    auto const kills{view.entity_ledger().combat_kills()};
    ASSERT_EQ(kills.size(), 2u);
    EXPECT_EQ(kills[0].killer, interceptor);
    EXPECT_EQ(kills[0].victim, missile);
    EXPECT_EQ(kills[1].killer, view.player()->unique_entity_id);
    EXPECT_EQ(kills[1].victim, interceptor);

    press_missile(simulation);
    simulation.advance(dt);
    auto const replacement{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(replacement.size(), 1u);
    EXPECT_NE(replacement.front(), missile);
    EXPECT_TRUE(view.ordnance().missile_active(replacement.front()));
}

TEST(Ordnance, HullImpactChainsMinesOnceAndCreditsTheOriginalPlayer) {
    auto data{scenario()};
    data.runtime.ordnance.player_missile_speed = 1000.f;
    data.runtime.ordnance.player_missile_radius = 10.f;
    using Archetype = levels::EntityArchetype;
    data.entities.push_back({.id = levels::EntityId{"first"},
                             .archetype = Archetype::Mine,
                             .position = {100., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"second"},
                             .archetype = Archetype::Mine,
                             .position = {135., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"rock"},
                             .archetype = Archetype::Asteroid,
                             .position = {165., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"target"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Red,
                             .position = {135., 30., 0.},
                             .health = settings::PositiveHealth{Health{40}}});
    data.entities.push_back({.id = levels::EntityId{"friendly"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Blue,
                             .position = {118., 20., 0.},
                             .health = settings::PositiveHealth{Health{200}}});

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const view{simulation.read_access()};
    auto const authored{LevelSimTestAccess::level_entity_ids(simulation)};
    auto const player{authored[0]};
    auto const first_mine{authored[1]};
    auto const red_factory{authored[4]};
    auto const blue_factory{authored[5]};
    auto const& lookups{view.entity_tables().lookups};
    ASSERT_TRUE(lookups.has_live_handle(first_mine));
    EXPECT_EQ(lookups.for_type(EntityType::Mine).entries()[first_mine.index()].team(),
              unowned_entity_team);
    EXPECT_TRUE(view.infrastructure().teams(EntityType::Mine).empty());
    EXPECT_TRUE(view.infrastructure().teams(EntityType::Asteroid).empty());

    simulation.start();
    press_missile(simulation);
    simulation.advance(simulation.clock().tick_period());
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 3u);
    EXPECT_EQ(blasts[0].kind, ordnance::BlastKind::PlayerMissile);
    EXPECT_NEAR(blasts[0].location.x(), 94.f, 0.001f);
    EXPECT_EQ(blasts[1].kind, ordnance::BlastKind::Mine);
    EXPECT_EQ(blasts[2].kind, ordnance::BlastKind::Mine);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Mine).empty());
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Asteroid).empty());
    EXPECT_FALSE(lookups.has_live_handle(red_factory));
    EXPECT_EQ(view.entity_tables().health.health(blue_factory), Health{120});
    auto const kills{view.entity_ledger().combat_kills()};
    ASSERT_EQ(kills.size(), 1u);
    EXPECT_EQ(kills[0].killer, player);
    EXPECT_EQ(kills[0].victim, red_factory);
}

TEST(Ordnance, InitialContactWithAStationaryHullTriggersAMine) {
    auto data{scenario()};
    data.entities.push_back({.id = levels::EntityId{"mine"},
                             .archetype = levels::EntityArchetype::Mine,
                             .position = {100., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"rock"},
                             .archetype = levels::EntityArchetype::Asteroid,
                             .position = {104., 0., 0.}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    auto const view{simulation.read_access()};
    ASSERT_EQ(view.frame_events().blasts.size(), 1u);
    EXPECT_EQ(view.frame_events().blasts.front().kind, ordnance::BlastKind::Mine);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Mine).empty());
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Asteroid).empty());
    EXPECT_TRUE(view.entity_ledger().combat_kills().empty());
}

TEST(Ordnance, TeamlessAsteroidCanSpawnFromAnAuthoredTimer) {
    auto const reader{levels::authoring::DefinitionReader{
        std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} / "LevelScripts"}};
    auto const definition{levels::authoring::tests::read_test_level(
        reader, R"(
      (level :id 'ordnance-timer :title "Ordnance timer"
        :camera (camera :look-at '(mine) :offset-direction #(-1 0 0) :distance 1000)
        :settings game-settings
        :entities (list
          (entity :id 'mine :archetype 'mine :position #(0 0 0))
          (entity :id 'rock :archetype 'asteroid :position #(30000 0 0) :spawn-at 0.1))))",
        R"((import "Settings/level-defaults.scm" game-settings))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());
    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};
    auto const view{simulation.read_access()};
    ASSERT_EQ(view.infrastructure().ids(EntityType::Mine).size(), 1u);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Asteroid).empty());
    simulation.start();
    simulation.advance(0.5);
    auto const asteroids{view.infrastructure().ids(EntityType::Asteroid)};
    ASSERT_EQ(asteroids.size(), 1u);
    EXPECT_TRUE(view.infrastructure().teams(EntityType::Asteroid).empty());
    EXPECT_EQ(view.entity_tables().health.health(asteroids[0]), Health{1});
}

auto missile_scenario() -> SimulationScenario {
    SimulationScenario data;
    data.runtime.clock_settings.tick_rate = Frequency::make(8);
    data.runtime.collision.grid_spec = {{64, 64, 8}, {{16.f, 16.f, 64.f}}};
    for (auto type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_half_extents(type, {3.f, 3.f, 3.f});
    }
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    data.runtime.entity_geometry.missile_platform_power_socket = {};
    data.runtime.entity_geometry.missile_platform_fire_socket = {};
    data.runtime.entity_geometry.generator_power_out_socket = {};
    data.runtime.economy.link_damage_per_tick = 0;
    auto& settings{data.runtime.ordnance};
    settings.platform_start_stagger = 0.f;
    settings.platform_cooldown = 0.f;
    settings.missile_speed = 160.f;
    settings.missile_radius = 15.f;
    settings.missile_damage = 40;
    using Archetype = levels::EntityArchetype;
    data.entities.push_back({.id = levels::EntityId{"launcher"},
                             .archetype = Archetype::MissilePlatform,
                             .team = Team::Blue});
    data.runtime.economy.generator_connection_range = 200.f;
    add_test_generator(data, {0.f, 100.f, 0.f}, Team::Blue);
    data.entities.push_back({.id = levels::EntityId{"target"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Red,
                             .position = {300., 0., 0.}});
    return data;
}

TEST(Ordnance, MissileLeavesLauncherHullAndDetonatesOnTheClosestStaticWall) {
    auto data{missile_scenario()};
    data.runtime.collision.static_bounds.add({46.f, -5.f, -5.f}, {48.f, 5.f, 5.f});
    data.entities.push_back({.id = levels::EntityId{"bystander"},
                             .archetype = levels::EntityArchetype::PointsFactory,
                             .team = Team::Blue,
                             .position = {43., 12., 0.},
                             .health = settings::PositiveHealth{Health{100}}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(2 * dt);
    auto const view{simulation.read_access()};
    auto const missiles{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(missiles.size(), 1u);
    auto const missile{missiles[0]};
    auto const bounds{LevelSimTestAccess::spatial_queries(simulation).entity_collision_bounds()};
    EXPECT_TRUE(std::ranges::contains(bounds.entity_ids(), missile));
    EXPECT_NEAR(
        view.entity_tables().locations.const_view<EntityType::Missile>()[missile].x(), 20., 0.001);
    simulation.advance(2 * dt);
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 1u);
    EXPECT_EQ(blasts[0].kind, ordnance::BlastKind::Missile);
    EXPECT_NEAR(blasts[0].location.x(), 43.f, 0.001f);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
    EXPECT_EQ(view.entity_tables().health.health(EntityId{1, EntityType::PointsFactory}),
              Health{60});
}

TEST(Ordnance, RemoteDetonationsAddressOneOfTwoLiveMissilesById) {
    auto data{missile_scenario()};
    data.runtime.ordnance.player_missile_speed = 160.f;
    data.runtime.ordnance.player_missile_radius = 25.f;
    player::PlayerSpawnData player;
    player.team = Team::Blue;
    player.transform.location = {0., -150., 0.};
    player.config.cruise_speed = NonNegativeFinite<float>::make(0.f);
    player.health = {Health{500}, Health{500}};
    add_player_spawn(data, player);
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(2 * dt);
    auto const view{simulation.read_access()};
    auto const platform_missiles{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(platform_missiles.size(), 1u);
    auto const guided{platform_missiles.front()};

    press_missile(simulation);
    simulation.advance(dt);
    auto const missiles{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(missiles.size(), 2u);
    auto const unguided{missiles.front() == guided ? missiles.back() : missiles.front()};
    auto& missile_sim{LevelSimTestAccess::ordnance(simulation)};
    ASSERT_TRUE(missile_sim.missile_active(guided));
    ASSERT_TRUE(missile_sim.missile_active(unguided));

    // The player issues the same request as the explicit command on this tick.
    press_missile(simulation);
    missile_sim.request_detonation(unguided);
    simulation.advance(dt);
    ASSERT_EQ(view.frame_events().blasts.size(), 1u);
    EXPECT_EQ(view.frame_events().blasts.front().kind, ordnance::BlastKind::PlayerMissile);
    EXPECT_FALSE(missile_sim.missile_active(unguided));
    EXPECT_TRUE(missile_sim.missile_active(guided));
    auto const previous{view.entity_tables().locations.const_view<EntityType::Missile>()[guided]};

    missile_sim.request_detonation(unguided);
    simulation.advance(dt);
    EXPECT_TRUE(view.frame_events().blasts.empty());
    ASSERT_TRUE(missile_sim.missile_active(guided));
    auto const current{view.entity_tables().locations.const_view<EntityType::Missile>()[guided]};
    EXPECT_GT(current.x(), previous.x());

    missile_sim.request_detonation(guided);
    simulation.advance(dt);
    ASSERT_EQ(view.frame_events().blasts.size(), 1u);
    EXPECT_EQ(view.frame_events().blasts.front().kind, ordnance::BlastKind::Missile);
    EXPECT_EQ(view.frame_events().blasts.front().location, Vector3f{current});
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
}

TEST(Ordnance, InterceptedMissileBlastsOnceAndCreditsItsRetiredLauncher) {
    auto data{missile_scenario()};
    data.entities.push_back({.id = levels::EntityId{"bystander"},
                             .archetype = levels::EntityArchetype::PointsFactory,
                             .team = Team::Green,
                             .position = {40., 12., 0.},
                             .health = settings::PositiveHealth{Health{40}}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(2 * dt);
    auto const view{simulation.read_access()};
    auto const missiles{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(missiles.size(), 1u);
    auto const missile{missiles[0]};
    EntityId const launcher{0, EntityType::MissilePlatform};
    EntityId const defender{0, EntityType::PointsFactory};
    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    damage.add(missile, view.entity_tables().health.health(missile).value(), defender);
    damage.add(launcher, view.entity_tables().health.health(launcher).value(), defender);
    simulation.advance(dt);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
    EXPECT_TRUE(view.infrastructure().ids(EntityType::MissilePlatform).empty());
    EXPECT_TRUE(view.frame_events().blasts.empty());
    simulation.advance(2 * dt);
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 1u);
    EXPECT_EQ(blasts[0].kind, ordnance::BlastKind::Missile);
    EXPECT_NEAR(blasts[0].location.x(), 40.f, 0.001f);
    EXPECT_EQ(view.entity_ledger().kills(launcher), 1u);
    EXPECT_EQ(view.entity_ledger().kills(defender), 2u);
}

TEST(Ordnance, MissileLosingItsTargetDetonatesAtItsLastPosition) {
    auto data{missile_scenario()};
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(2 * dt);
    auto const view{simulation.read_access()};
    EntityId const target{0, EntityType::PointsFactory};
    LevelSimTestAccess::damage_queue(simulation)
        .add(target, view.entity_tables().health.health(target).value(), {});
    simulation.advance(dt);
    ASSERT_EQ(view.infrastructure().ids(EntityType::Missile).size(), 1u);
    simulation.advance(dt);
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 1u);
    EXPECT_NEAR(blasts[0].location.x(), 40.f, 0.001f);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
}

TEST(Ordnance, OpposingMissilesCollideEnRouteToTheirTargets) {
    auto data{missile_scenario()};
    // Keep both launchers aimed at their opposing factories instead of the off-axis generators.
    data.runtime.economy.power_weapon_attack_weight = 0.f;
    using Archetype = levels::EntityArchetype;
    data.entities.push_back({.id = levels::EntityId{"red-launcher"},
                             .archetype = Archetype::MissilePlatform,
                             .team = Team::Red,
                             .position = {60., 0., 0.},
                             .rotation = {0., 180., 0.}});
    add_test_generator(data, {60.f, 100.f, 0.f}, Team::Red);
    data.entities.push_back({.id = levels::EntityId{"blue-target"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Blue,
                             .position = {-300., 0., 0.}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(2 * dt);
    auto const view{simulation.read_access()};
    ASSERT_EQ(view.infrastructure().ids(EntityType::Missile).size(), 2u);
    simulation.advance(dt);
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 2u);
    auto const x0{blasts[0].location.x()};
    auto const x1{blasts[1].location.x()};
    EXPECT_NEAR(std::min(x0, x1), 26.f, .001f);
    EXPECT_NEAR(std::max(x0, x1), 34.f, .001f);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
}

TEST(Ordnance, MissileFollowsAMovingTargetAndCreditsItsLauncherOnImpact) {
    auto data{missile_scenario()};
    data.entities.pop_back();
    add_capital_spawn(
        data, {300.f, 0.f, 0.f}, Team::Red, 60.f, 60.f, settings::PositiveHealth{Health{40}});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(2 * dt);
    auto const view{simulation.read_access()};
    auto const ids{view.infrastructure().ids(EntityType::Missile)};
    ASSERT_EQ(ids.size(), 1u);
    auto const missile{ids[0]};
    EntityId const target{0, EntityType::CapitalShip};
    auto const velocity{LevelSimTestAccess::velocities(simulation).view<EntityType::CapitalShip>()};
    velocity.set(target, {0., 80., 0.});
    simulation.advance(2 * dt);
    velocity.set(target, {});
    EXPECT_GT(view.entity_tables().velocities.const_view<EntityType::Missile>()[missile].y(), 0.);
    simulation.advance(2.);
    ASSERT_EQ(view.frame_events().blasts.size(), 1u);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
    EXPECT_FALSE(view.entity_tables().lookups.has_live_handle(target));
    EXPECT_EQ(view.entity_ledger().kills(EntityId{0, EntityType::MissilePlatform}), 1u);
}

TEST(Ordnance, MissileTimeoutStopsItsFlightBetweenTickBoundaries) {
    auto data{missile_scenario()};
    data.runtime.ordnance.missile_lifetime = 0.2f;
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(3 * simulation.clock().tick_period());
    auto const view{simulation.read_access()};
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 1u);
    EXPECT_NEAR(blasts[0].location.x(), 32.f, 0.001f);
    EXPECT_TRUE(view.infrastructure().ids(EntityType::Missile).empty());
}
}
