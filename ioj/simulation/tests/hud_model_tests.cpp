#include "support/simulation_test_support.h"
#include <ioj/presentation/hud_model.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/vector_value_math.h>

#include <numbers>
#include <optional>

namespace ioj::sim::tests {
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
    EXPECT_FALSE(hud.advance((1.0 / hud_tick_rate.hz()), initial, std::nullopt).entity_counts());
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
        hud.advance(14.25 * (1.0 / hud_tick_rate.hz()), updated, std::nullopt).entity_counts());
    EXPECT_EQ((hud.entity_count_data()[team, type]), 1);
    auto const changes{hud.advance(2.5 * (1.0 / hud_tick_rate.hz()), updated, std::nullopt)};
    EXPECT_TRUE(changes.entity_counts());
    EXPECT_EQ((hud.entity_count_data()[team, type]), 0);
}

TEST(HudModel, PlayerStatusAndFlightRetainPayloads) {
    auto const fixture{make_fixture()};
    SimulationScenario data{make_simulation_data(fixture)};
    constexpr auto sqrt_half{std::numbers::sqrt2_v<float> / 2.f};
    auto player{make_player_spawn(fixture, {{0.f, 0.f, sqrt_half, sqrt_half}, {10.f, 20.f, 30.f}})};
    player.body_transform = {{sqrt_half, 0.f, 0.f, sqrt_half}, {1.f, 0.f, 0.f}};
    player.middle_socket = {{}, {0.f, 1.f, 0.f}};
    player.team = Team::Blue;
    player.health = {Health{37}, Health{100}};
    add_player_spawn(data, player);

    WorldlessSimulationTest harness{std::move(data).compile()};

    presentation::HudModel hud;
    auto const& simulation{harness.simulation()};
    auto const initial{presentation::sample_player_hud(simulation)};
    ASSERT_TRUE(initial);
    auto counts{simulation.entity_ledger().count_alive_per_team_and_type()};
    hud.initialise(counts, initial);
    ASSERT_TRUE(hud.player_data());
    EXPECT_EQ(hud.player_data()->health.health.value(), 37);
    EXPECT_EQ(hud.player_data()->health.max_health.value(), 100);

    auto const& aim_socket{hud.player_data()->aim_socket};
    EXPECT_EQ(aim_socket, initial->aim_socket);
    EXPECT_TRUE(almost_equal(aim_socket.location, Vector3f{10.f, 21.f, 31.f}, 1.e-5f));
    EXPECT_TRUE(almost_equal(aim_socket.forward(), Vector3f{0.f, 1.f, 0.f}, 1.e-5f));

    counts[player.team, EntityType::PlayerShip] = 0;
    auto const changes{hud.advance(0.25, counts, std::nullopt)};
    EXPECT_TRUE(changes.entity_counts());
    EXPECT_FALSE(changes.player_status());
    EXPECT_FALSE(changes.player_flight());
    ASSERT_TRUE(hud.player_data());
    EXPECT_EQ(hud.player_data()->health, initial->health);
    EXPECT_EQ(hud.player_data()->aim_socket, initial->aim_socket);
}

}
