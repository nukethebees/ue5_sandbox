#include "../support/simulation_test_support.h"
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/testing/structural_diff.h>

#include <memory_resource>
#include <optional>

namespace ioj::sim {
using ioj::testing::structurally_equal;
TEST(WorldlessSpaceGameSimulation, EntityLedgerCountsTeams) {
    tests::SimulationScenario data{tests::make_simulation_data(tests::make_fixture())};
    TeamCounts const expected_team_counts{std::array{0, 1, 2, 3, 4, 5}};
    EntityCounts expected_type_counts{};
    std::int32_t actor_index{};
    for (auto const team : EnumTraits<Team>::values) {
        auto const team_entity_count{expected_team_counts[team]};
        expected_type_counts[team, EntityType::CapitalShip] = team_entity_count;
        for (std::int32_t i{}; i < team_entity_count; ++i) {
            tests::add_capital_spawn(data,
                                     Vector3f{static_cast<float>(actor_index * 5000),
                                              static_cast<float>(std::to_underlying(team) * 5000),
                                              4360.f},
                                     team,
                                     5.f,
                                     60.f);
            ++actor_index;
        }
    }

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    simulation.advance(0.1);
    EXPECT_PRED_FORMAT2(structurally_equal,
                        expected_type_counts,
                        simulation.entity_ledger().count_alive_per_team_and_type());
}
}
