#include "support/simulation_test_support.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/presentation/hud_changes.h>
#include <ioj/presentation/hud_model.h>
#include <ioj/sim/entities/team_entity_array.h>

#include <array>
#include <optional>

namespace ioj::sim::tests {
static_assert(sizeof(presentation::HudChanges) == 1);

TEST(HudModel, InitialCachesAndChangeDetectionNeedNoWidget) {
    EntityCounts initial{};
    initial[Team::Blue, EntityType::CapitalShip] = 1;
    initial[Team::Red, EntityType::CapitalShip] = 1;

    presentation::HudModel hud;
    EXPECT_FALSE(hud.active());
    hud.initialise(initial, std::nullopt);

    EXPECT_TRUE(hud.active());
    EXPECT_FALSE(hud.player_data());
    auto const& counts{hud.entity_count_data()};
    EXPECT_EQ((counts[Team::Blue, EntityType::CapitalShip]), 1);
    EXPECT_EQ((counts[Team::Red, EntityType::CapitalShip]), 1);
    auto const changes{hud.force_sample(initial, std::nullopt)};
    EXPECT_FALSE(changes.entity_counts());
    EXPECT_FALSE(changes.player_status());
    EXPECT_FALSE(changes.player_flight());

    hud.deactivate();
    EXPECT_FALSE(hud.active());
    EXPECT_FALSE(hud.player_data());
    EXPECT_FALSE(hud.advance(hud.seconds_per_tick(), initial, std::nullopt).entity_counts());
}

TEST(HudModel, EntityCountsPollAtConfiguredPeriodWithoutWidgets) {
    EntityCounts initial{};
    initial[Team::Red, EntityType::CapitalShip] = 1;
    presentation::HudModel hud;
    hud.initialise(initial, std::nullopt);

    auto const team{Team::Red};
    auto const type{EntityType::CapitalShip};
    EntityCounts const updated{};
    EXPECT_FALSE(
        hud.advance(14.25 * hud.seconds_per_tick(), updated, std::nullopt).entity_counts());
    EXPECT_EQ((hud.entity_count_data()[team, type]), 1);
    auto const changes{hud.advance(2.5 * hud.seconds_per_tick(), updated, std::nullopt)};
    EXPECT_TRUE(changes.entity_counts());
    EXPECT_EQ((hud.entity_count_data()[team, type]), 0);
}

TEST(HudModel, PlayerStatusAndFlightRetainPayloads) {
    auto const fixture{make_fixture()};
    SimulationScenario data{make_simulation_data(fixture)};
    auto player{make_player_spawn(fixture)};
    player.team = Team::Blue;
    player.health = {Health{37}, Health{100}};
    add_player_spawn(data, player);

    WorldlessSimulationTest harness{std::move(data).compile()};

    auto& simulation{harness.simulation()};
    auto const& ship{*simulation.player_ship_simulation()};
    presentation::HudModel hud;
    auto const frame = [&] { return bridge::level_frame(simulation); };
    auto const initial{frame()};
    hud.initialise(initial.entity_counts, initial.player);
    ASSERT_TRUE(hud.player_data());
    EXPECT_EQ(hud.player_data()->status.health.health.value(), 37);
    EXPECT_EQ(hud.player_data()->status.health.max_health.value(), 100);

    harness.queue_damage(std::array{ship.unique_entity_id}, 5);
    simulation.start();
    harness.advance(0.05);
    auto const updated{frame()};
    hud.force_sample(updated.entity_counts, updated.player);

    ASSERT_TRUE(hud.player_data());
    EXPECT_EQ(hud.player_data()->status.health.health.value(), 32);
    auto const socket{ship.get_middle_socket()};
    EXPECT_EQ(hud.player_data()->flight.crosshair_origin, socket.location);
    EXPECT_EQ(hud.player_data()->flight.crosshair_direction, socket.forward());
}

}
