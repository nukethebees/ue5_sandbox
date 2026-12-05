#include <ioj/sim/entities/entity_instance_handle.h>
#include <ioj/sim/entities/unowned_entity_team.h>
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

TEST(EntityInstanceHandle, OwnerEncodingRepresentsEveryFactionAndUnowned) {
    for (auto const team : EnumTraits<Team>::values) {
        EntityInstanceHandle handle{123, team, 3};
        EXPECT_TRUE(handle.is_valid());
        EXPECT_EQ(handle.team(), team);
        handle.set_team(unowned_entity_team);
        EXPECT_TRUE(handle.is_valid());
        EXPECT_EQ(handle.index(), 123u);
        EXPECT_EQ(handle.team(), unowned_entity_team);
        EXPECT_EQ(EntityInstanceHandle::from_raw(handle.raw_value()), handle);
    }

    EntityInstanceHandle const unowned{262143, unowned_entity_team, 3};
    EXPECT_TRUE(unowned.is_valid());
    EXPECT_EQ(EntityInstanceHandle::from_canonical_raw(unowned.raw_value()).team(),
              unowned_entity_team);
    EXPECT_FALSE(EntityInstanceHandle::from_raw(EntityInstanceHandle::invalid_value).is_valid());
    EXPECT_FALSE(
        EntityInstanceHandle::from_raw(6u << EntityInstanceHandle::team_layout.offset).is_valid());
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
