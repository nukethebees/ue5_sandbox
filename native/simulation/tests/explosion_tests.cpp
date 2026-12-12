#include "support/collision_agent_storage.h"
#include <ioj/presentation/explosions.h>
#include <ioj/sim/explosions.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory_resource>
#include <vector>

namespace ioj::sim::tests {
TEST(Explosions, DamageStacksAndHitsTouchingBoxesOnce) {
    CollisionQueryFixture fixture;
    fixture.initialise_queries();
    auto const player{fixture.owners.spawn(EntityType::PlayerShip)};
    auto const edge{fixture.owners.spawn(EntityType::CapitalShip, {100, 0, 0})};
    fixture.owners.spawn(EntityType::Turret, {100, 100, 0});
    fixture.rebuild();

    auto& memory{*std::pmr::new_delete_resource()};
    Explosions queue{memory};
    DamageQueue damage{memory};
    std::pmr::vector<ExplosionEvent> events;
    queue.initialise({100, PositiveFinite<float>{90.f}}, {250, PositiveFinite<float>{90.f}});
    queue.enqueue({{}, missile_explosion, player});
    queue.enqueue({{}, mine_explosion});
    queue.resolve(fixture.queries, damage, events, memory);
    ASSERT_EQ(events.size(), 2U);
    auto const hits{damage.all_events().const_view()};
    ASSERT_EQ(hits.num(), 4U);
    auto const ids{hits.damaged_entities()};
    EXPECT_EQ(std::ranges::count(ids, player), 2);
    EXPECT_EQ(std::ranges::count(ids, edge), 2);
    EXPECT_EQ(hits.damage_amounts()[0], 250);
    EXPECT_EQ(hits.damage_amounts()[2], 100);

    queue.resolve(fixture.queries, damage, events, memory);
    EXPECT_EQ(events.size(), 2U);
}

TEST(ExplosionPresentation, GroupsByResolutionTickAndFreezesWhilePaused) {
    presentation::Explosions effects{*std::pmr::new_delete_resource()};
    effects.initialize({}, 0.25);
    std::array<ExplosionEvent, 2> const blasts{
        {{{1, 2, 3}, mine_explosion}, {{4, 5, 6}, missile_explosion}}};
    std::array<FrameEventCounts, 3> ticks{};
    ticks[1].explosions = 1;
    ticks[2].explosions = 2;
    presentation::FrameEvents events{};
    events.ticks = ticks;
    events.explosions = blasts;
    auto const frame{effects.update(SimTick{3}, events)};
    ASSERT_EQ(frame.spawns.size(), 2U);
    EXPECT_EQ(frame.spawns[0].centre, blasts[0].location);
    EXPECT_NE(frame.spawns[0].configuration, frame.spawns[1].configuration);
    ASSERT_EQ(frame.ranges.size(), 2U);
    EXPECT_FLOAT_EQ(frame.ranges[0].spawn_time, 0.5f);
    EXPECT_FLOAT_EQ(frame.ranges[1].spawn_time, 0.75f);
    auto const paused{effects.update(SimTick{3}, {})};
    EXPECT_TRUE(paused.spawns.empty());
    EXPECT_EQ(paused.simulation_time, frame.simulation_time);
}
}
