#include "support/collision_agent_storage.h"
#include "support/simulation_clock.h"
#include <ioj/presentation/explosion_effects.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/time/sim_clock.h>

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

    SimClock clock;
    clock.reset();
    Missiles missiles{memory, {}, clock};
    missiles.request_launch({}, {1, 0, 0}, player);
    missiles.request_launch({100, 0, 0}, {-1, 0, 0}, edge);
    EntityLedger ledger;
    auto& tables{fixture.owners.entity_tables};
    missiles.commit_launches(ledger, tables);
    auto const missile_ids{missiles.entities().entity_ids()};
    damage.reset();
    damage.add(missile_ids[0], 50, {});
    damage.add(missile_ids[1], 10, player);
    damage.add(missile_ids[0], 10, edge);
    damage.add(missile_ids[1], 50, {});
    FrameMemoryResource scratch{4096};
    damage.prepare(tables, {}, &scratch);
    std::pmr::vector<EntityId> removals;
    EntityDeathInfo deaths{memory};
    events.clear();
    auto const hits_by_missile{damage.events_for(EntityType::Missile)};
    ASSERT_EQ(hits_by_missile.recipients.size(), 2U);
    EXPECT_EQ(hits_by_missile.recipients[0], (IndexSpan{0, 2}));
    EXPECT_EQ(hits_by_missile.recipients[1], (IndexSpan{2, 2}));
    missiles.resolve(tables, damage, queue, deaths, removals);
    EXPECT_EQ(deaths.num(), 2U);
    EXPECT_TRUE(events.empty());
    missiles.commit_removals(tables, removals, scratch);
    EXPECT_EQ(missiles.entities().num(), 0U);
    events.clear();
    damage.reset();
    queue.resolve(fixture.queries, damage, events);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events.back().location, (Vector3f{100, 0, 0}));
    EXPECT_EQ(events.front().location, Vector3f{});
    EXPECT_GT(std::ranges::count(damage.all_events().const_view().instigators(), player), 0);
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
