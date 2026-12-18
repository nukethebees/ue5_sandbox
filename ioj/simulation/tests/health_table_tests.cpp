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

TEST(EntityTables, PreservesHealthAndTeamAfterRetirement) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter, {}, {}, 50, Team::Red)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 75)};
    auto const second{owners.spawn(EntityType::Fighter, {}, {}, 25)};

    tables.remove({&first, 1});

    auto const healths{tables.healths()};
    EXPECT_EQ(healths[team_agent_index(first)], Health{50});
    EXPECT_EQ(healths[team_agent_index(second)], Health{25});
    EXPECT_EQ(tables.teams()[team_agent_index(first)], Team::Red);
    EXPECT_EQ(healths[team_agent_index(capital)], Health{75});
}

} // namespace ioj::sim::tests
