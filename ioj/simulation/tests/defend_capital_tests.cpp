#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_test_support.h"
#include <ioj/column_math.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <memory_resource>
#include <optional>
#include <vector>

namespace ioj::sim::tests::defend_capital {
auto script_root() -> std::filesystem::path {
    return std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} / "LevelScripts";
}

auto capital_id(LevelSim const& simulation, levels::LevelDefinition const& level, char const* name)
    -> EntityId {
    auto const& capital{level.entity(levels::EntityId{name})};
    auto const index{&capital - level.entities().data()};
    return LevelSimTestAccess::level_entity_ids(simulation)[index];
}

auto first_wave_history(LevelSim const& simulation, std::uint32_t count, Team team) -> std::string {
    auto const& ledger{simulation.entity_ledger()};
    auto const history{ledger.history()};
    auto const teams{simulation.entity_tables().teams()};
    auto const states{history.life_state()};
    auto const death_ticks{history.death_ticks()};
    std::string report;
    for (std::uint32_t i{}; i < count; ++i) {
        EntityId const id{i, EntityType::Fighter};
        auto const row{ledger.history_index(id)};
        if (teams[team_agent_index(id)] != team) {
            continue;
        }

        auto const state{states[row]};
        if (state == LifeState::Alive) {
            report += std::format(" #{} alive;", i);
        } else {
            report += std::format(" #{} {} death at tick {};",
                                  i,
                                  state == LifeState::Combat ? "combat" : "unattributed",
                                  death_ticks[row].value());
        }
    }

    return report;
}

TEST(DefendCapital, BothTeamsLeaveTheirLaunchSlotsToAttackTheOpposingObjective) {
    auto const path{script_root() / "defend_capital/defend_capital.scm"};
    auto const level{levels::authoring::DefinitionReader{script_root()}.read_level_file(path)};
    ASSERT_TRUE(level) << levels::format_diagnostics(level.error());

    auto built{make_level_simulation_init_data(*level, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(*built), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const blue_capital{capital_id(simulation, *level, "capitalship-blue")};
    auto const red_objective{capital_id(simulation, *level, "capitalship-red2")};
    auto const clearance{
        2.f * simulation.spatial_query_manager().entity_type_radius(EntityType::Fighter)};
    auto const dt{simulation.clock().tick_period()};
    auto const tick_limit{static_cast<int>(std::round(80.0 / dt))};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    struct Launch {
        EntityId id;
        Vector3f position;
        bool departed{};
    };
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    std::vector<Launch> first_wave;
    std::uint32_t first_wave_issued{};
    int blue_departures{};
    bool blue_attacking{};
    bool red_departed{};
    auto observe_first_wave = [&](std::uint32_t issued) {
        auto const fighters{simulation.fighters().entities()};
        auto const count{fighters.num()};
        auto const ids{fighters.entity_ids()};
        auto const& tables{simulation.entity_tables()};
        auto const locations{tables.locations(EntityType::Fighter)};
        auto const teams{tables.teams()};

        if (first_wave_issued == 0) {
            first_wave_issued = issued;
            if (issued == 0) {
                return;
            }

            EXPECT_EQ(count, issued);
            std::uint32_t blue_count{};
            for (std::uint32_t row{}; row < count; ++row) {
                if (teams[team_agent_index(ids[row])] == Team::Blue) {
                    ++blue_count;
                }
                first_wave.push_back({ids[row], locations[row]});
            }
            EXPECT_EQ(blue_count, 6U);

            return;
        }

        auto const targets{fighters.target_ids()};
        for (std::uint32_t row{}; row < count; ++row) {
            auto const launch{std::ranges::find(first_wave, ids[row], &Launch::id)};
            ASSERT_NE(launch, first_wave.end());
            if (size(locations[row] - launch->position) > clearance) {
                auto const team{teams[team_agent_index(ids[row])]};
                if (team == Team::Blue && !launch->departed) {
                    launch->departed = true;
                    ++blue_departures;
                }

                blue_attacking |= team == Team::Blue && targets[row] == red_objective;
                red_departed |= team == Team::Red && targets[row] == blue_capital;
            }
        }
    };

    simulation.start();
    for (int tick{}; tick < tick_limit; ++tick) {
        if (simulation.state() == LevelState::Stopped) {
            break;
        }

        simulation.advance(dt);
        auto const issued{simulation.entity_ledger().issued_counts()[EntityType::Fighter]};
        if ((blue_departures < 6 || !blue_attacking || !red_departed) &&
            (first_wave_issued == 0 || issued == first_wave_issued)) {
            ASSERT_NO_FATAL_FAILURE(observe_first_wave(issued));
        }
    }

    ASSERT_GT(first_wave_issued, 0u) << "Capitals launch fighters";
    EXPECT_EQ(blue_departures, 6);
    EXPECT_TRUE(blue_attacking)
        << "A Blue fighter clears its launch slot targeting capitalship-red2."
        << first_wave_history(simulation, first_wave_issued, Team::Blue);
    EXPECT_TRUE(red_departed) << "A Red fighter clears its launch slot targeting capitalship-blue."
                              << first_wave_history(simulation, first_wave_issued, Team::Red);
    EXPECT_EQ(simulation.state(), LevelState::Stopped)
        << "The level finishes within 80 simulated seconds";
}

struct OutcomeCase {
    char const* name;
    double seconds_before_decision;
    std::vector<Team> destroyed_capitals;
    Team winner;
};

class DefendCapitalOutcome : public ::testing::TestWithParam<OutcomeCase> {};

TEST_P(DefendCapitalOutcome, AwardsVictoryOnTheDecidingTick) {
    auto const& scenario{GetParam()};
    // Keep the live level rules but isolate their inputs from incidental combat.
    auto const level{ioj::levels::authoring::tests::read_test_level(
        levels::authoring::DefinitionReader{script_root()},
        R"(
      (copy-with original
        (:settings (settings :tick (tick :tick-rate 1)))
        (:static-collision (list))
        (:entities (list
          (entity :id 'playership :archetype 'player-fighter :team 'blue :position #(0 10000 0))
          (entity :id 'capitalship-blue :archetype 'capital-ship :team 'blue
                  :position #(-20000 0 0) :initial-spawn-delay 90)
          (entity :id 'capitalship-red2 :archetype 'capital-ship :team 'red
                  :position #(20000 0 0) :initial-spawn-delay 90)))))",
        R"((import "defend_capital/defend_capital.scm" (level-definition original)))")};
    ASSERT_TRUE(level) << levels::format_diagnostics(level.error());
    auto built{make_level_simulation_init_data(*level, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    WorldlessSimulationTest harness{std::move(*built)};
    auto& simulation{harness.simulation()};
    simulation.start();
    ASSERT_FALSE(simulation.advance(scenario.seconds_before_decision));

    std::vector<EntityId> victims;
    for (auto const team : scenario.destroyed_capitals) {
        victims.push_back(capital_id(
            simulation, *level, team == Team::Blue ? "capitalship-blue" : "capitalship-red2"));
    }

    harness.queue_kills(victims, {});
    auto const result{simulation.advance(simulation.clock().tick_period())};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->winner, scenario.winner);
}

INSTANTIATE_TEST_SUITE_P(
    LevelRules,
    DefendCapitalOutcome,
    ::testing::Values(OutcomeCase{"RedObjectiveDestroyedEarly", 1, {Team::Red}, Team::Blue},
                      OutcomeCase{"BlueCapitalDestroyedEarly", 1, {Team::Blue}, Team::Red},
                      OutcomeCase{"RedObjectiveSurvivesDeadline", 59, {}, Team::Red},
                      OutcomeCase{"RedObjectiveDestroyedOnDeadline", 59, {Team::Red}, Team::Blue},
                      OutcomeCase{
                          "SimultaneousCapitalLosses", 1, {Team::Blue, Team::Red}, Team::Blue}),
    [](auto const& info) { return info.param.name; });
}
