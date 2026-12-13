#include "support/collision_agent_storage.h"
#include <ioj/presentation/explosions.h>
#include <ioj/sim/explosions.h>
#include <ioj/sim/missiles.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory_resource>
#include <vector>

namespace ioj::sim::tests {
TEST(ExplosionSystem, DamageStacksAndHitsTouchingBoxesOnce) {
    CollisionQueryFixture fixture;
    fixture.initialise_queries();
    auto const player{fixture.owners.spawn(EntityType::PlayerShip)};
    auto const edge{fixture.owners.spawn(EntityType::CapitalShip, {100, 0, 0})};
    fixture.owners.spawn(EntityType::Turret, {100, 100, 0});
    fixture.rebuild();

    auto& memory{*std::pmr::new_delete_resource()};
    ExplosionSystem queue{memory};
    DamageQueue damage{memory};
    std::pmr::vector<ExplosionEvent> events;
    queue.initialise({100, PositiveFinite<float>{90.f}}, {250, PositiveFinite<float>{90.f}});
    queue.enqueue({{}, BlastKind::Missile, player});
    queue.enqueue({{}, BlastKind::Mine});
    queue.resolve(fixture.queries, damage, events);
    ASSERT_EQ(events.size(), 2U);
    auto const hits{damage.all_events().const_view()};
    ASSERT_EQ(hits.num(), 4U);
    auto const ids{hits.damaged_entities()};
    EXPECT_EQ(std::ranges::count(ids, player), 2);
    EXPECT_EQ(std::ranges::count(ids, edge), 2);
    EXPECT_EQ(hits.damage_amounts()[0], 250);
    EXPECT_EQ(hits.damage_amounts()[2], 100);

    queue.resolve(fixture.queries, damage, events);
    EXPECT_EQ(events.size(), 2U);

    // Both launchers fire through their own bounds on the same tick.
    Missiles missiles{memory};
    missiles.initialise({}, 1.f / 60.f);
    missiles.request_launch({}, {1, 0, 0}, player);
    missiles.request_launch({100, 0, 0}, {-1, 0, 0}, edge);
    missiles.commit_launches();
    std::pmr::vector<MissileIndex> removals;
    missiles.simulate(
        fixture.queries, fixture.owners.entity_tables.lookups, queue, removals, memory);
    missiles.commit_removals(removals);
    EXPECT_EQ(missiles.entities().num(), 0U);

    events.clear();
    damage.reset();
    queue.resolve(fixture.queries, damage, events);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_FLOAT_EQ(events.front().location.x(), 90.f);
    EXPECT_FLOAT_EQ(events.back().location.x(), 10.f);
    auto const instigators{damage.all_events().const_view().instigators()};
    EXPECT_GE(std::ranges::count(instigators, player), 2);
    EXPECT_GE(std::ranges::count(instigators, edge), 2);
}

TEST(ExplosionPresentation, GroupsByResolutionTickAndFreezesWhilePaused) {
    presentation::ExplosionEffects effects{*std::pmr::new_delete_resource()};
    effects.initialize({}, 0.25);
    std::array<ExplosionEvent, 2> const blasts{
        {{{1, 2, 3}, BlastKind::Mine}, {{4, 5, 6}, BlastKind::Missile}}};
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
