#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_fixture.h"
#include <ioj/sim/entities/unowned_entity_team.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <gtest/gtest.h>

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

    data.runtime.ordnance.bomb_speed = 160.f;
    data.runtime.ordnance.bomb_fuse = 2.f;
    data.runtime.ordnance.bomb_radius = 25.f;
    data.runtime.ordnance.bomb_damage = 30;
    data.runtime.ordnance.mine_radius = 40.f;
    data.runtime.ordnance.mine_damage = 40;
    player::PlayerSpawnData player;
    player.team = Team::Blue;
    player.config.cruise_speed = NonNegativeFinite<float>::make(0.f);
    player.health = {Health{500}, Health{500}};
    add_player_spawn(data, player);
    return data;
}

void press_bomb(LevelSim& simulation) {
    constexpr std::array presses{player::PlayerInputKind::BombPressed};
    simulation.append_player_input({.events = presses});
}

TEST(Ordnance, SecondPressDetonatesAtCurrentPositionAndDamagesTheFiringShip) {
    auto data{scenario()};
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    press_bomb(simulation);
    simulation.advance(dt);
    auto const launched{simulation.read_access().ordnance().bomb_location()};
    ASSERT_TRUE(launched);
    EXPECT_NEAR(launched->x(), 20.f, 0.001f);
    EXPECT_TRUE(simulation.read_access().frame_events().blasts.empty());

    press_bomb(simulation);
    simulation.advance(dt);
    auto const view{simulation.read_access()};
    ASSERT_EQ(view.frame_events().blasts.size(), 1u);
    EXPECT_EQ(view.frame_events().blasts.front().kind, ordnance::BlastKind::PlayerBomb);
    EXPECT_EQ(view.frame_events().blasts.front().location, *launched);
    EXPECT_FALSE(view.ordnance().bomb_location());
    EXPECT_EQ(view.entity_tables().health.health(view.player()->unique_entity_id), Health{470});
    simulation.advance(dt);
    EXPECT_TRUE(view.frame_events().blasts.empty());
}

TEST(Ordnance, FuseExpiresBetweenTickBoundaries) {
    auto data{scenario()};
    data.runtime.ordnance.bomb_fuse = 0.2f;
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    press_bomb(simulation);
    simulation.advance(2 * simulation.clock().tick_period());
    auto const& events{simulation.read_access().frame_events()};
    ASSERT_EQ(events.ticks.size(), 2u);
    EXPECT_EQ(events.ticks[0].blasts, 0u);
    EXPECT_EQ(events.ticks[1].blasts, 1u);
    ASSERT_EQ(events.blasts.size(), 1u);
    EXPECT_NEAR(events.blasts[0].location.x(), 32.f, 0.001f);
    EXPECT_FALSE(simulation.read_access().ordnance().bomb_location());
}

TEST(Ordnance, HullImpactChainsMinesOnceAndCreditsTheOriginalPlayer) {
    auto data{scenario()};
    data.runtime.ordnance.bomb_speed = 1000.f;
    data.runtime.ordnance.bomb_radius = 10.f;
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
    press_bomb(simulation);
    simulation.advance(simulation.clock().tick_period());
    auto const& blasts{view.frame_events().blasts};
    ASSERT_EQ(blasts.size(), 3u);
    EXPECT_EQ(blasts[0].kind, ordnance::BlastKind::PlayerBomb);
    EXPECT_NEAR(blasts[0].location.x(), 97.f, 0.001f);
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
    auto const definition{levels::authoring::tests::read_test_level(reader, R"(
      (level :id 'ordnance-timer :title "Ordnance timer"
        :camera (camera :look-at '(mine) :offset-direction '(-1 0 0) :distance 1000)
        :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
        :entities (list
          (entity :id 'mine :archetype 'mine :position '(0 0 0))
          (entity :id 'rock :archetype 'asteroid :position '(30000 0 0) :spawn-at 0.1))))")};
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
}
