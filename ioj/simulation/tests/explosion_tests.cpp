#include "support/collision_agent_storage.h"
#include "support/simulation_clock.h"
#include <ioj/presentation/explosion_effects.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/time/sim_clock.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory_resource>
#include <vector>

namespace ioj::sim::tests {
TEST(DamageQueue, PreservesBatchesAcrossGrowthAndReset) {
    DamageQueue damage;
    auto const& events{damage.all_events()};
    EXPECT_EQ(events.size(), 0U);
    EXPECT_EQ(events.capacity(), 0U);

    EntityId const player{0, EntityType::PlayerShip};
    EntityId const target{3, EntityType::CapitalShip};
    auto const first{damage.append_uninitialised(1)};
    first.damaged_entities()[0] = target;
    first.damage_amounts()[0] = 17;
    first.instigators()[0] = player;

    auto const capacity{events.capacity()};
    EXPECT_EQ(damage.append_uninitialised(0).size(), 0U);
    EXPECT_EQ(events.size(), 1U);
    EXPECT_EQ(events.capacity(), capacity);

    auto const next{damage.append_uninitialised(capacity)};
    ASSERT_EQ(next.size(), capacity);
    std::ranges::fill(next.damaged_entities(), target);
    std::ranges::fill(next.damage_amounts(), 23);
    std::ranges::fill(next.instigators(), EntityId{});

    auto const grown{events.capacity()};
    EXPECT_GT(grown, capacity);
    ASSERT_EQ(events.size(), capacity + 1);
    EXPECT_EQ(events.damaged_entities()[0], target);
    EXPECT_EQ(events.damage_amounts()[0], 17);
    EXPECT_EQ(events.instigators()[0], player);
    auto const tail{events.slice(1, capacity)};
    EXPECT_EQ(std::ranges::count(tail.damaged_entities(), target), capacity);
    EXPECT_EQ(std::ranges::count(tail.damage_amounts(), 23), capacity);
    EXPECT_EQ(std::ranges::count(tail.instigators(), EntityId{}), capacity);

    damage.reset();
    EXPECT_EQ(events.size(), 0U);
    EXPECT_EQ(events.capacity(), grown);
    auto const reused{damage.append_uninitialised(1)};
    reused.damaged_entities()[0] = player;
    reused.damage_amounts()[0] = 42;
    reused.instigators()[0] = target;
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events.damaged_entities()[0], player);
    EXPECT_EQ(events.damage_amounts()[0], 42);
    EXPECT_EQ(events.instigators()[0], target);
}

TEST(ExplosionSystem, DamageStacksAndHitsTouchingBoxesOnce) {
    CollisionQueryFixture fixture;
    auto const player{fixture.owners.spawn(EntityType::PlayerShip)};
    auto const edge{fixture.owners.spawn(EntityType::CapitalShip, {100, 0, 0})};
    fixture.owners.spawn(EntityType::Turret, {100, 100, 0});
    fixture.owners.refresh(fixture.queries);

    auto& memory{*std::pmr::new_delete_resource()};
    ExplosionSystem queue{memory};
    DamageQueue damage;
    std::pmr::vector<ExplosionEvent> events;
    queue.initialise({100, PositiveFinite<float>{90.f}}, {250, PositiveFinite<float>{90.f}});
    queue.enqueue({{}, BlastKind::Missile, player});
    queue.enqueue({{}, BlastKind::Mine});
    queue.resolve(fixture.queries, damage, events);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].configuration, BlastKind::Missile);
    EXPECT_EQ(events[1].configuration, BlastKind::Mine);
    auto const hits{damage.all_events().view()};
    ASSERT_EQ(hits.size(), 4U);
    EXPECT_TRUE(
        std::ranges::equal(hits.damaged_entities(), std::array{player, edge, player, edge}));
    EXPECT_TRUE(std::ranges::equal(hits.damage_amounts(), std::array{250, 250, 100, 100}));
    EXPECT_TRUE(
        std::ranges::equal(hits.instigators(), std::array{player, player, EntityId{}, EntityId{}}));

    queue.resolve(fixture.queries, damage, events);
    EXPECT_EQ(events.size(), 2U);
    EXPECT_EQ(damage.all_events().size(), 4U);
}

TEST(ExplosionPresentation, GroupsByResolutionTickAndFreezesWhilePaused) {
    presentation::ExplosionEffects effects{*std::pmr::new_delete_resource()};
    SimClock clock{{.tick_rate = Frequency{4.0}}};
    clock.reset();
    effects.initialize({}, clock);
    clock.add_time(0.75);
    while (clock.try_tick()) {
        advance_to(clock, SimulationPhase::ResolutionCommit);
        clock.complete_tick();
    }
    std::array<ExplosionEvent, 2> const blasts{
        {{{1, 2, 3}, BlastKind::Mine}, {{4, 5, 6}, BlastKind::Missile}}};
    std::array<FrameEventCounts, 3> ticks{};
    ticks[1].explosions = 1;
    ticks[2].explosions = 2;
    presentation::FrameEvents events{};
    events.ticks = ticks;
    events.explosions = blasts;
    auto const frame{effects.update(clock, events)};
    ASSERT_EQ(frame.spawns.size(), 2U);
    EXPECT_EQ(frame.spawns[0].centre, blasts[0].location);
    EXPECT_NE(frame.spawns[0].configuration, frame.spawns[1].configuration);
    ASSERT_EQ(frame.ranges.size(), 2U);
    EXPECT_FLOAT_EQ(frame.ranges[0].spawn_time, 0.5f);
    EXPECT_FLOAT_EQ(frame.ranges[1].spawn_time, 0.75f);
    auto const paused{effects.update(clock, {})};
    EXPECT_TRUE(paused.spawns.empty());
    EXPECT_EQ(paused.simulation_time, frame.simulation_time);
}
}
