#include <ioj/sim/entities/entity_instance_handle.h>
#include <ioj/sim/sim_clock.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {
static_assert(sizeof(EntityInstanceHandle) == sizeof(std::uint32_t));
static_assert(EntityInstanceHandle::index_layout.bits == 18);
static_assert(EntityInstanceHandle::team_layout.offset == 18);
static_assert(EntityInstanceHandle::health_state_layout.offset == 21);

TEST(EntityInstanceHandle, RepresentsTheMaximumRowWithoutTouchingReservedBits) {
    EntityInstanceHandle result;
    EXPECT_FALSE(result.is_valid());
    result = EntityInstanceHandle{262143, Team::Yellow, 3};
    EXPECT_TRUE(result.is_valid());
    EXPECT_EQ(result.index(), 262143u);
    EXPECT_EQ(result.raw_value() >> 23, 0u);
}

TEST(EntityInstanceHandle, RowRepairPreservesPublishedMetadata) {
    EntityInstanceHandle handle{17, Team::Green, 1};
    handle.set_index(2);
    EXPECT_EQ(handle.index(), 2u);
    EXPECT_EQ(handle.team(), Team::Green);
    EXPECT_EQ(handle.health_state(), 1);
    handle.set_health_state(0);
    EXPECT_EQ(handle.index(), 2u);
    EXPECT_EQ(handle.team(), Team::Green);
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
