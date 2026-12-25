#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {
TEST(EntityLedger, PreservesKillCountsAfterDeath) {
    EntityTables indexes;
    EntityLedger ledger;
    EXPECT_EQ(ledger.count_alive(), 0);

    EntityId killer;
    ledger.record_spawns(indexes.teams(), EntityType::Turret, Team::Green, {&killer, 1});
    EXPECT_EQ(ledger.kills(killer), 0);

    EntityId first_victim;
    ledger.record_spawns(
        indexes.teams(), EntityType::CapitalShip, Team::Yellow, {&first_victim, 1});
    EXPECT_EQ(ledger.count_alive(), 2);

    EntityDeathInfo deaths;
    ledger.record_death(indexes.teams(), first_victim, killer, {1.f, 2.f, 3.f}, SimTick{4}, deaths);
    ledger.record_death(indexes.teams(), killer, {}, {}, SimTick{4}, deaths);

    EntityId second_victim;
    ledger.record_spawns(indexes.teams(), EntityType::Fighter, Team::Blue, {&second_victim, 1});
    EXPECT_EQ(ledger.count_alive(), 1);
    ledger.record_death(indexes.teams(), second_victim, killer, {}, SimTick{6}, deaths);

    EXPECT_EQ(ledger.kills(killer), 2u);
    EXPECT_EQ(ledger.count_alive(), 0);

    EXPECT_EQ((ledger.count_kills(Team::Green)), 2u);
}

} // namespace ioj::sim::tests
