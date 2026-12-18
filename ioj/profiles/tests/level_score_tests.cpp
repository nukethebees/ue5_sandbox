#include <ioj/bridge/completed_level.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/level_score.h>

#include <gtest/gtest.h>

namespace ioj::profiles {
TEST(LevelScore, RequiresAPlayerAndAScorableEndReason) {
    CompletedLevel level{
        .metadata = {.id = levels::LevelId{"timed"}},
        .reason = sim::RunEndReason::DurationReached,
        .winner = {},
        .player_team = {},
        .outcome = LevelOutcome::Stopped,
        .elapsed_time = {},
        .player_team_kills = 0,
    };
    EXPECT_FALSE(make_level_score(level, 17));

    level.player_team = Team::Blue;
    EXPECT_TRUE(make_level_score(level, 17));

    level.reason = sim::RunEndReason::WorldEnd;
    EXPECT_FALSE(make_level_score(level, 17));

    level.reason = sim::RunEndReason::OrchestratorReset;
    EXPECT_FALSE(make_level_score(level, 17));
}
}
