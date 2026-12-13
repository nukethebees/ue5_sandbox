#include "support/collision_agent_storage.h"
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace ioj::sim::tests {
TEST(HealthTable, SeparatesFixedTypeRangesAndCopiesBulkValues) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 900)};
    std::array const fighters{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    health.scatter_health(EntityRuns{fighters}, std::array{Health{30}, Health{40}});
    auto const values{health.healths(EntityType::Fighter)};
    EXPECT_EQ(values[fighters[0].index()], Health{30});
    EXPECT_EQ(values[fighters[1].index()], Health{40});
    EXPECT_EQ(std::as_const(health).healths(capital.entity_type())[capital.index()].value(), 900);
}

TEST(HealthTable, DamageStopsAtLethalHitWithPermutedStorage) {
    constexpr auto type{EntityType::Fighter};
    std::array const ids{EntityId{0, type}, EntityId{1, type}};
    EntityTables direct;
    direct.scatter_health(EntityRuns{ids}, std::array{Health{30}, Health{10}});

    struct PermutedHealth {
        std::array<Health, 2> values{Health{10}, Health{30}};
        auto operator[](std::size_t index) -> Health& { return values[1 - index]; }
    } permuted;

    std::array const amounts{4, 7, 5, 12};
    auto const resolve{[&](auto& values) {
        EXPECT_EQ(apply_damage(values[ids[1].index()], amounts, {1, 3}), 2U);
        EXPECT_EQ(apply_damage(values[ids[0].index()], amounts, {0, 1}), 1U);
    }};
    auto const healths{direct.healths(type)};
    resolve(healths);
    resolve(permuted);
    EXPECT_EQ(healths[ids[0].index()], Health{26});
    EXPECT_EQ(healths[ids[1].index()], Health{-2});
    EXPECT_EQ(permuted.values[1], healths[ids[0].index()]);
    EXPECT_EQ(permuted.values[0], healths[ids[1].index()]);
}

TEST(HealthTable, WritesHealthDirectlyThroughBorrowedViews) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    std::array const ids{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    auto const view{health.healths(EntityType::Fighter)};
    auto const read{std::as_const(health).healths(EntityType::Fighter)};

    view[ids[0].index()] = Health{100};
    view[ids[1].index()] = Health{80};
    EXPECT_EQ(read[ids[0].index()].value(), 100);
    EXPECT_EQ(read[ids[1].index()].value(), 80);

    view[ids[1].index()] = Health{60};
    EXPECT_EQ(read[ids[1].index()].value(), 60);
}

TEST(EntityTables, PreservesDirectSlotsAcrossCompaction) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter, {}, {}, 50, Team::Red)};
    auto const second{owners.spawn(EntityType::Fighter)};
    tables.healths(second.entity_type())[second.index()] = Health{25};
    auto const* slot{&tables.healths(second.entity_type())[second.index()]};
    owners.remove(first);
    EXPECT_EQ(&tables.healths(second.entity_type())[second.index()], slot);
    EXPECT_EQ(tables.rows(first.entity_type())[first.index()], EntityTables::missing_row);
    EXPECT_EQ(tables.healths(EntityType::Fighter).size(),
              entity_lifetime_capacities[EntityType::Fighter]);
    EXPECT_EQ(tables.healths(second.entity_type()) [second.index()], Health { 25 });
    EXPECT_EQ(tables.teams(EntityType::Fighter)[first.index()], Team::Red);
}

TEST(EntityTables, KeepsRetiredIdsInvalidAndOtherTypeHealthUnchanged) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 75)};
    auto const second{owners.spawn(EntityType::Fighter)};
    tables.healths(first.entity_type())[first.index()] = Health{0};
    EXPECT_NE(tables.rows(first.entity_type())[first.index()], EntityTables::missing_row);
    owners.remove(first);
    EXPECT_EQ(tables.healths(capital.entity_type()) [capital.index()], Health { 75 });
    EXPECT_EQ(tables.rows(first.entity_type())[first.index()], EntityTables::missing_row);
    EXPECT_NE(tables.rows(second.entity_type())[second.index()], EntityTables::missing_row);
}

} // namespace ioj::sim::tests
