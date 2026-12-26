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
#include <span>
#include <vector>

namespace ioj::sim::tests {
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
    auto const& hits{damage.all_events()};
    ASSERT_EQ(hits.size(), 4U);
    std::span const ids{hits.damaged_entities(), hits.size()};
    EXPECT_EQ(std::ranges::count(ids, player), 2);
    EXPECT_EQ(std::ranges::count(ids, edge), 2);
    EXPECT_TRUE(std::ranges::equal(std::span{hits.damage_amounts(), hits.size()},
                                   std::array{250, 250, 100, 100}));
    EXPECT_TRUE(std::ranges::equal(std::span{hits.instigators(), hits.size()},
                                   std::array{player, player, EntityId{}, EntityId{}}));

    queue.resolve(fixture.queries, damage, events);
    EXPECT_EQ(events.size(), 2U);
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
