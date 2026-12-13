#include <ioj/sim/entities/entity_instance_handle.h>
#include <ioj/sim/sim_clock.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {
static_assert(sizeof(EntityInstanceHandle) == sizeof(std::uint32_t));
static_assert(EntityInstanceHandle::index_layout.bits == 18);

TEST(EntityInstanceHandle, RepresentsTheMaximumRowWithoutTouchingReservedBits) {
    EntityInstanceHandle result;
    EXPECT_FALSE(result.is_valid());
    result = EntityInstanceHandle{262143};
    EXPECT_TRUE(result.is_valid());
    EXPECT_EQ(result.index(), 262143u);
    EXPECT_EQ(result.raw_value() >> 18, 0u);
}

TEST(EntityInstanceHandle, RowRepairPreservesValidity) {
    EntityInstanceHandle handle{17};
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
