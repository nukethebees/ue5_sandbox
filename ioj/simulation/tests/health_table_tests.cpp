#include "support/collision_agent_storage.h"
#include <ioj/memory/virtual_region.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_table.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <vector>

namespace ioj::sim::tests {
TEST(HealthTable, IndependentLifetimeBatches) {
    using enum EntityType;
    EntityLedger ledger;
    EntityTables tables;
    auto const& stored{tables.healths()};
    auto const check_sizes{[&] {
        for (auto const type : entity_type_health_bearing_values) {
            EXPECT_EQ(stored.size(type), ledger.issued_counts()[type]);
            EXPECT_EQ(tables.ids(type).size(), ledger.issued_counts()[type]);
        }
    }};
    for (auto const type : entity_type_health_bearing_values) {
        EXPECT_TRUE(stored.values(type).empty());
    }

    constexpr std::array teams{Team::Red, Team::Blue};
    constexpr std::array turret_health{Health{11}, Health{22}};
    std::array<EntityId, 2> turrets;
    ledger.record_spawns(tables.teams(), Turret, teams, turrets);
    tables.append(Turret, turrets.front().index(), turret_health);
    check_sizes();
    EXPECT_EQ(turrets[0], (EntityId{0, Turret}));
    EXPECT_EQ(turrets[1], (EntityId{1, Turret}));

    std::array<EntityId, 2> fighters;
    ledger.record_spawns(tables.teams(), Fighter, teams, fighters);
    tables.append(Fighter, fighters.front().index(), fighters.size(), Health{33});
    check_sizes();
    ASSERT_EQ(fighters[0], (EntityId{0, Fighter}));
    ASSERT_EQ(fighters[1], (EntityId{1, Fighter}));
    EXPECT_EQ(stored[fighters[0]], Health{33});
    tables.healths()[fighters[0]] = Health{7};

    constexpr std::array capital_health{Health{44}, Health{55}};
    std::array<EntityId, 2> capitals;
    ledger.record_spawns(tables.teams(), CapitalShip, teams, capitals);
    tables.append(CapitalShip, capitals.front().index(), capital_health);
    check_sizes();
    EXPECT_EQ(capitals[0], (EntityId{0, CapitalShip}));
    EXPECT_EQ(capitals[1], (EntityId{1, CapitalShip}));

    constexpr auto batch_size{memory::commitment_granularity / sizeof(Health)};
    std::vector<EntityId> reinforcements(batch_size);
    ledger.record_spawns(tables.teams(), Fighter, Team::Green, reinforcements);
    tables.append(Fighter, reinforcements.front().index(), batch_size, Health{66});
    check_sizes();
    EXPECT_EQ(reinforcements.front(), (EntityId{2, Fighter}));
    EXPECT_EQ(reinforcements.back(), (EntityId{batch_size + 1, Fighter}));

    EXPECT_TRUE(std::ranges::equal(stored.values(Turret), turret_health));
    EXPECT_TRUE(std::ranges::equal(stored.values(CapitalShip), capital_health));
    auto const values{stored.values(Fighter)};
    ASSERT_EQ(values.size(), fighters.size() + batch_size);
    EXPECT_EQ(stored[fighters[0]], Health{7});
    EXPECT_EQ(stored[fighters[1]], Health{33});
    EXPECT_TRUE(std::ranges::all_of(values.subspan(fighters.size()),
                                    [](Health value) { return value == Health{66}; }));
}

TEST(EntityTables, PreservesHealthAndTeamAfterRetirement) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter, {}, {}, 50, Team::Red)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 75)};
    auto const second{owners.spawn(EntityType::Fighter, {}, {}, 25)};

    tables.remove({&first, 1});

    auto const& healths{tables.healths()};
    EXPECT_EQ(healths[first], Health{50});
    EXPECT_EQ(healths[second], Health{25});
    EXPECT_EQ(tables.teams()[team_agent_index(first)], Team::Red);
    EXPECT_EQ(healths[capital], Health{75});
}

} // namespace ioj::sim::tests
