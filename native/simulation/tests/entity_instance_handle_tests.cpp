#include <ioj/sim/entities/simulation_tables.h>
#include <ioj/sim/sim_clock.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {
static_assert(sizeof(FighterRow) == sizeof(std::uint32_t));
static_assert(FighterRow::index_layout.bits == 20);

TEST(FighterRow, RepresentsTheMaximumRowWithoutTouchingReservedBits) {
    FighterRow result;
    EXPECT_FALSE(result.is_valid());
    result = FighterRow{1048575};
    EXPECT_TRUE(result.is_valid());
    EXPECT_EQ(result.index(), 1048575u);
    EXPECT_EQ(result.raw_value() >> 20, 0u);
}

TEST(FighterRow, RowRepairPreservesValidity) {
    FighterRow handle{17};
    handle.set_index(2);
    EXPECT_EQ(handle.index(), 2u);
    EXPECT_TRUE(handle.is_valid());
}

TEST(SimulationPhases, RejectsBackwardsTransitionsAndSkippedStages) {
    EXPECT_FALSE(SimClock::permits_transition(SimulationPhase::ResolutionCommit,
                                              SimulationPhase::Resolution));
    EXPECT_FALSE(
        SimClock::permits_transition(SimulationPhase::Thinking, SimulationPhase::Preparation));
    EXPECT_FALSE(
        SimClock::permits_transition(SimulationPhase::Thinking, SimulationPhase::Resolution));
    EXPECT_FALSE(
        SimClock::permits_transition(SimulationPhase::BetweenTicks, SimulationPhase::Thinking));
}

}
