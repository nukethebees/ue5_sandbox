#include "support/collision_agent_storage.h"
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

#include <array>

namespace ioj::sim::tests {
TEST(DamageResolution, StopsAtFirstLethalHitInRecipientRange) {
    std::array const amounts{4, 7, 5, 12};
    Health health{10};
    EXPECT_EQ(apply_damage(health, amounts, {1, 3}), 2U);
    EXPECT_EQ(health, Health{-2});
}

TEST(EntityTables, PreservesDirectSlotsAcrossCompaction) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter, {}, {}, 50, Team::Red)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 75)};
    auto const second{owners.spawn(EntityType::Fighter, {}, {}, 25)};
    tables.orientations(EntityType::Fighter).set(1, {1, 0, 0, 0});

    owners.remove(first);

    auto const rows{tables.rows(EntityType::Fighter)};
    EXPECT_EQ(rows[first.index()], EntityTables::missing_row);
    EXPECT_TRUE(owners.ledger.is_valid_unique_id(first));
    ASSERT_EQ(rows[second.index()], 0U);
    EXPECT_EQ(owners.fighters.const_view().entity_ids()[0], second);
    EXPECT_EQ(tables.orientations(EntityType::Fighter)[0].x(), 1.f);

    auto const healths{tables.healths()};
    EXPECT_EQ(healths[team_agent_index(first)], Health{50});
    EXPECT_EQ(healths[team_agent_index(second)], Health{25});
    EXPECT_EQ(tables.teams()[team_agent_index(first)], Team::Red);
    EXPECT_EQ(healths[team_agent_index(capital)], Health{75});
}

} // namespace ioj::sim::tests
