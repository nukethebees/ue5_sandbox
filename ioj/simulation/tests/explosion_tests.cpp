#include "support/collision_agent_storage.h"
#include "support/simulation_clock.h"
#include <ioj/presentation/explosion_effects.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/health_manager.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/virtual_array.h>

#include <gtest/gtest.h>

#include <array>
#include <memory_resource>

namespace ioj::sim::tests {
TEST(ExplosionSystem, DamageStacksAndHitsTouchingBoxesOnce) {
    CollisionQueryFixture fixture;
    auto const player{fixture.owners.spawn(EntityType::PlayerShip, {}, {}, 500)};
    auto const edge{fixture.owners.spawn(EntityType::CapitalShip, {100, 0, 0}, {}, 250)};
    auto const outside{fixture.owners.spawn(EntityType::Turret, {100, 100, 0})};
    fixture.owners.refresh(fixture.queries);

    auto& memory{*std::pmr::new_delete_resource()};
    ExplosionSystem queue;
    Missiles missiles{memory, {}, SimClock{}};
    HealthManager manager;
    EntityDeathInfo deaths;
    HealthManager::Removals removals;
    VirtualArray<ExplosionEvent> events;
    auto& tables{fixture.owners.entity_tables};
    auto& ledger{fixture.owners.ledger};
    auto const resolve{[&](SimTick tick) {
        queue.resolve(fixture.queries, manager, events);
        manager.resolve_changes(tables, ledger, missiles, queue, tick, deaths, removals);
    }};

    queue.initialise({100, PositiveFinite<float>{90.f}}, {250, PositiveFinite<float>{90.f}});
    queue.enqueue({{}, BlastKind::Missile, player});
    queue.enqueue({{}, BlastKind::Mine});
    resolve(SimTick{});
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(tables.healths()[player], Health{150});
    EXPECT_EQ(tables.healths()[edge], Health{0});
    EXPECT_EQ(tables.healths()[outside], Health{100});
    ASSERT_EQ(deaths.size(), 1U);
    EXPECT_EQ(deaths.victims()[0], edge);
    EXPECT_EQ(deaths.killers()[0], player);
    EXPECT_EQ(ledger.kills(player), 1U);

    resolve(SimTick{1});
    EXPECT_EQ(events.size(), 2U);
    EXPECT_EQ(deaths.size(), 1U);
    EXPECT_EQ(tables.healths()[player], Health{150});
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
