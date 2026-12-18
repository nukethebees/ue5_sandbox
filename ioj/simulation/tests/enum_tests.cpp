#include <ioj/expr_kind.h>
#include <ioj/levels/level_outcome.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/expressions/leaf_data_handle.h>
#include <ioj/sim/levels/run_end_reason.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

namespace ioj::sim::tests {
template <typename Enum, std::size_t Count>
void expect_serialized_names(std::array<Enum, Count> const& values,
                             std::array<char const*, Count> const& names) {
    for (std::size_t index{}; index < Count; ++index) {
        SCOPED_TRACE(names[index]);
        EXPECT_EQ(to_serialized_string(values[index]), names[index]);
    }
}

TEST(IojEnums, EntityTypeSerializedNames) {
    using enum EntityType;
    expect_serialized_names(
        std::array{PlayerShip, Turret, CapitalShip, Fighter, Mine, Missile},
        std::array{
            "player_ship", "turret", "capital_ship", "capital_ship_fighter", "mine", "missile"});
}

TEST(IojEnums, ExpressionKindSerializedNames) {
    using enum ExprKind;
    std::array const kinds{All,
                           Any,
                           Not,
                           Xor,
                           EntityDestroyed,
                           EntityReachedPosition,
                           TimerElapsed,
                           LatchedTrue,
                           LatchedFalse,
                           EntityKillsReached};
    expect_serialized_names(kinds,
                            std::array{"all-of",
                                       "any-of",
                                       "not-of",
                                       "xor-of",
                                       "entity-destroyed",
                                       "entity-reached-position",
                                       "timer-elapsed",
                                       "latched-true",
                                       "latched-false",
                                       "entity-kills-reached"});
}

static_assert(sizeof(ExprHandle) == 4);
static_assert(sizeof(LeafDataHandle) == 4);

TEST(IojEnums, TeamSerializedNames) {
    using enum Team;
    expect_serialized_names(std::array{White, Red, Green, Blue, Magenta, Yellow},
                            std::array{"white", "red", "green", "blue", "magenta", "yellow"});
}

TEST(IojEnums, LevelOutcomeAndEndReasonSerializedNames) {
    expect_serialized_names(
        std::array{LevelOutcome::Victory, LevelOutcome::Defeat, LevelOutcome::Stopped},
        std::array{"victory", "defeat", "stopped"});
    using enum RunEndReason;
    std::array const reasons{LevelCompleted, DurationReached, OrchestratorReset, WorldEnd};
    expect_serialized_names(
        reasons,
        std::array{"level_completed", "duration_reached", "orchestrator_reset", "world_end"});
}

} // namespace ioj::sim::tests
