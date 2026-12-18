#include <ioj/frame_memory_resource.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/expressions/condition_manager.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/expressions/timers.h>
#include <ioj/sim/levels/level_event_manager.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace ioj::sim::tests {
TEST(LevelEvents, ConsumesIndependentStreamsInFifoOrder) {
    static_assert(sizeof(EventHandle) == sizeof(std::uint32_t));
    LevelEventManager data;
    auto const spawn_first{data.add_spawn_event({0, 1})};
    auto const spawn_second{data.add_spawn_event({1, 1})};
    auto const stop{data.add_stop_event(RunEndReason::DurationReached)};
    EventHandle const pause{0, EventKind::Pause};
    LevelEventManager manager{std::move(data)};
    EXPECT_FALSE(manager.consume_tick_end_event());
    EXPECT_FALSE(manager.consume_preparation_event());

    for (auto const event : std::array{pause, spawn_second, stop, spawn_first}) {
        manager.enqueue(event);
    }
    EXPECT_EQ(manager.consume_preparation_event(), spawn_second);
    EXPECT_EQ(manager.consume_tick_end_event(), pause);
    EXPECT_TRUE(std::ranges::equal(manager.pending_preparation_events(), std::array{spawn_first}));
    EXPECT_TRUE(std::ranges::equal(manager.pending_tick_end_events(), std::array{stop}));
    EXPECT_EQ(manager.consume_tick_end_event(), stop);
    EXPECT_FALSE(manager.consume_tick_end_event());
    EXPECT_EQ(manager.consume_preparation_event(), spawn_first);
    EXPECT_FALSE(manager.consume_preparation_event());

    manager.enqueue(pause);
    EXPECT_EQ(manager.consume_tick_end_event(), pause);
    EXPECT_FALSE(manager.consume_tick_end_event());
}

struct EventConditions {
    void evaluate() { conditions.evaluate({ledger, timers, {}, tables, {}, scratch}); }

    ConditionManager conditions;
    Timers timers;
    EntityLedger ledger;
    EntityTables tables;
    FrameMemoryResource scratch{4096};
};

TEST(LevelEvents, RemovingFiredTriggersPreservesOrderAndNewRegistrationsWaitForCollection) {
    EventConditions samples;
    auto const early{samples.timers.add()};
    auto const late{samples.timers.add()};
    auto const early_condition{samples.conditions.add_timer_elapsed(early)};
    auto const late_condition{samples.conditions.add_timer_elapsed(late)};
    samples.timers.start(early, 1);
    samples.timers.start(late, 2);
    LevelEventManager manager;
    std::array<EventHandle, 5> events;
    for (auto& event : events) {
        event = manager.add_stop_event(RunEndReason::WorldEnd);
    }
    manager.add_trigger(late_condition, std::array{events[0], events[1]});
    manager.add_trigger(early_condition, std::array{events[2]});
    manager.add_trigger(late_condition, std::array{events[3]});
    samples.timers.tick(1);
    samples.evaluate();
    manager.collect_ready(samples.conditions);
    EXPECT_TRUE(std::ranges::equal(manager.tick_end_events(), std::array{events[2]}));

    manager.add_trigger(early_condition, std::array{events[4]});
    EXPECT_TRUE(std::ranges::equal(manager.tick_end_events(), std::array{events[2]}));
    samples.timers.tick(1);
    samples.evaluate();
    manager.collect_ready(samples.conditions);
    manager.collect_ready(samples.conditions);
    EXPECT_TRUE(
        std::ranges::equal(manager.tick_end_events(),
                           std::array{events[2], events[0], events[1], events[3], events[4]}));
}

}
