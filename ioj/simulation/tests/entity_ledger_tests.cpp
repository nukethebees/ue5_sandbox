#include "support/collision_agent_storage.h"
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {
TEST(DamageQueue, GroupsMixedOwnerEvents) {
    CollisionAgentStorage owners;
    auto const turret{owners.spawn(EntityType::Turret)};
    auto const capital{owners.spawn(EntityType::CapitalShip)};

    DamageQueue queue;
    queue.add(capital, 5, turret);
    queue.add(turret, 8, {});
    queue.add(capital, 13, turret);

    FrameMemoryResource frame_memory{4096};
    {
        FrameScratchScope scratch_scope{frame_memory};
        queue.prepare(owners.entity_tables, {}, &frame_memory);
    }

    auto const turret_events{queue.events_for(EntityType::Turret).events};
    ASSERT_EQ(turret_events.num(), 1);
    EXPECT_EQ(turret_events.damaged_entities()[0], turret);
    EXPECT_EQ(turret_events.damage_amounts()[0], 8);
    EXPECT_FALSE(turret_events.instigators()[0].is_valid());

    auto const capital_events{queue.events_for(EntityType::CapitalShip).events};
    ASSERT_EQ(capital_events.num(), 2);
    EXPECT_EQ(capital_events.damaged_entities()[0], capital);
    EXPECT_EQ(capital_events.damage_amounts()[0] + capital_events.damage_amounts()[1], 18);
    EXPECT_EQ(queue.events_for(EntityType::CapitalShip).recipients.size(), 1U);
    EXPECT_EQ(capital_events.instigators()[0], turret);
    EXPECT_EQ(capital_events.instigators()[1], turret);

    EXPECT_EQ(queue.all_events().num(), 3);

    queue.reset();
    EXPECT_TRUE(queue.all_events().is_empty());
    EXPECT_TRUE(queue.events_for(EntityType::CapitalShip).events.is_empty());
}

TEST(EntityLedger, PreservesKillCountsAfterDeath) {
    EntityTables indexes;
    EntityLedger ledger;
    EXPECT_EQ(ledger.count_alive(), 0);

    EntityId killer;
    ledger.record_spawns(indexes.teams(), EntityType::Turret, Team::Green, Health{1}, {&killer, 1});
    EXPECT_EQ(ledger.kills(killer), 0);
    EntityId first_victim;
    ledger.record_spawns(
        indexes.teams(), EntityType::CapitalShip, Team::Yellow, Health{1}, {&first_victim, 1});

    EntityDeathInfo deaths;
    deaths.add_defaulted(2);
    auto rows{deaths.view()};
    rows.victims()[0] = first_victim;
    rows.killers()[0] = killer;
    rows.reasons()[0] = DeathReason::Combat;
    rows.locations()[0] = {1.f, 2.f, 3.f};
    rows.victims()[1] = killer;
    rows.reasons()[1] = DeathReason::Unknown;
    ledger.record_deaths(indexes.teams(), deaths.const_view(), SimTick{4});

    EntityId second_victim;
    ledger.record_spawns(
        indexes.teams(), EntityType::Fighter, Team::Blue, Health{1}, {&second_victim, 1});
    deaths.set_num(1);
    rows = deaths.view();
    rows.victims()[0] = second_victim;
    ledger.record_deaths(indexes.teams(), deaths.const_view(), SimTick{6});

    EXPECT_EQ(ledger.kills(killer), 2u);
    EXPECT_EQ(ledger.count_alive(), 0);

    EXPECT_EQ((ledger.count_kills(Team::Green)), 2u);
}

} // namespace ioj::sim::tests
