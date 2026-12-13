#include "support/collision_agent_storage.h"
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

#include <array>

namespace ioj::sim::tests {
TEST(HealthTable, SeparatesFixedTypeRangesAndCopiesBulkValues) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 900)};
    std::array const fighters{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    auto const fighter_health{health.health_view(EntityType::Fighter)};
    std::ranges::copy(std::array{Health{30}, Health{40}}, fighter_health.healths.begin());
    std::array<Health, 2> copied;
    std::as_const(health).health_view(EntityType::Fighter).copy_to(fighters, copied);
    EXPECT_EQ(copied, (std::array<Health, 2>{Health{30}, Health{40}}));
    EXPECT_EQ(std::as_const(health).health_view(EntityType::CapitalShip).health(capital).value(),
              900);
}

TEST(HealthTable, WritesHealthDirectlyThroughBorrowedViews) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    std::array const ids{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    auto const view{health.health_view(EntityType::Fighter)};
    auto const read{std::as_const(health).health_view(EntityType::Fighter)};

    view.health(ids[0]) = Health{100};
    view.health(ids[1]) = Health{80};
    EXPECT_EQ(read.health(ids[0]).value(), 100);
    EXPECT_EQ(read.health(ids[1]).value(), 80);

    view.health(ids[1]) = Health{60};
    EXPECT_EQ(read.health(ids[1]).value(), 60);
}

TEST(EntityTables, TracksHealthAndRowsAcrossCompaction) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter, {}, {}, 50, Team::Red)};
    auto const second{owners.spawn(EntityType::Fighter)};
    tables.health_view(EntityType::Fighter).health(second) = Health{25};
    owners.remove(first);
    EXPECT_FALSE(tables.contains(first));
    EXPECT_EQ(tables.health_view(EntityType::Fighter).healths.size(), 1u);
    EXPECT_EQ(tables.health(second), Health{25});
    EXPECT_EQ(tables.teams(EntityType::Fighter)[first.index()], Team::Red);
}

TEST(EntityTables, KeepsRetiredIdsInvalidAndOtherTypeHealthUnchanged) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 75)};
    auto const second{owners.spawn(EntityType::Fighter)};
    tables.health_view(EntityType::Fighter).health(first) = Health{0};
    EXPECT_TRUE(tables.contains(first));
    owners.remove(first);
    EXPECT_EQ(tables.health(capital), Health{75});
    EXPECT_FALSE(tables.contains(first));
    EXPECT_EQ(tables.shared.fighter_lookup.const_view().fighters()[second.index()].index(), 0u);
}

} // namespace ioj::sim::tests
