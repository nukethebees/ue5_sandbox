#include <ioj/levels/team.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/team_table.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <vector>

namespace ioj::sim::tests {
TEST(EntityLedger, IndependentLifetimeTeamBatches) {
    using enum EntityType;
    EntityLedger ledger;
    TeamTable teams;
    auto const& stored{teams};
    auto const check_sizes{[&] {
        for (auto const type : entity_type_team_agent_values) {
            EXPECT_EQ(stored.size(type), ledger.issued_counts()[type]);
        }
    }};
    for (auto const type : entity_type_team_agent_values) {
        EXPECT_TRUE(stored.values(type).empty());
    }

    constexpr std::array turret_teams{Team::Red, Team::Blue};
    std::array<EntityId, 2> turrets;
    ledger.record_spawns(teams, Turret, turret_teams, turrets);
    check_sizes();
    EXPECT_EQ(turrets[0], (EntityId{0, Turret}));
    EXPECT_EQ(turrets[1], (EntityId{1, Turret}));

    constexpr std::array fighter_teams{Team::Blue, Team::Yellow};
    std::array<EntityId, 2> fighters;
    ledger.record_spawns(teams, Fighter, fighter_teams, fighters);
    check_sizes();
    ASSERT_EQ(fighters[0], (EntityId{0, Fighter}));
    ASSERT_EQ(fighters[1], (EntityId{1, Fighter}));

    constexpr std::array capital_teams{Team::Yellow, Team::Red};
    std::array<EntityId, 2> capitals;
    ledger.record_spawns(teams, CapitalShip, capital_teams, capitals);
    check_sizes();
    EXPECT_EQ(capitals[0], (EntityId{0, CapitalShip}));
    EXPECT_EQ(capitals[1], (EntityId{1, CapitalShip}));

    constexpr auto batch_size{memory::commitment_granularity / sizeof(Team)};
    std::vector<EntityId> reinforcements(batch_size);
    ledger.record_spawns(teams, Fighter, Team::Green, reinforcements);
    check_sizes();
    EXPECT_EQ(reinforcements.front(), (EntityId{2, Fighter}));
    EXPECT_EQ(reinforcements.back(), (EntityId{batch_size + 1, Fighter}));

    EXPECT_TRUE(std::ranges::equal(stored.values(Turret), turret_teams));
    EXPECT_TRUE(std::ranges::equal(stored.values(CapitalShip), capital_teams));
    auto const values{stored.values(Fighter)};
    ASSERT_EQ(values.size(), fighters.size() + batch_size);
    EXPECT_EQ(stored[fighters[0]], Team::Blue);
    EXPECT_EQ(stored[fighters[1]], Team::Yellow);
    EXPECT_TRUE(std::ranges::all_of(values.subspan(fighters.size()),
                                    [](Team team) { return team == Team::Green; }));

    auto const& alive{ledger.count_alive_per_team_and_type()};
    EXPECT_EQ((alive[Team::Red, Turret]), 1);
    EXPECT_EQ((alive[Team::Blue, Turret]), 1);
    EXPECT_EQ((alive[Team::Yellow, CapitalShip]), 1);
    EXPECT_EQ((alive[Team::Red, CapitalShip]), 1);
    EXPECT_EQ((alive[Team::Blue, Fighter]), 1);
    EXPECT_EQ((alive[Team::Yellow, Fighter]), 1);
    EXPECT_EQ((alive[Team::Green, Fighter]), batch_size);
}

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
