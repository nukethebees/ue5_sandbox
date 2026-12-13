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
    std::array<Health, 2> copied;
    gather_health(health, EntityRuns{fighters}, copied);
    EXPECT_EQ(copied, (std::array<Health, 2>{Health{30}, Health{40}}));
    EXPECT_EQ(std::as_const(health).health(capital).value(), 900);
}

TEST(HealthTable, DamageResolutionPreservesEventOrderWithPermutedStorage) {
    constexpr auto type{EntityType::Fighter};
    std::array const ids{EntityId{0, type}, EntityId{1, type}};
    EntityTables direct;
    direct.scatter_health(EntityRuns{ids}, std::array{Health{30}, Health{10}});

    struct PermutedHealth {
        std::array<Health, 2> values{Health{10}, Health{30}};
        auto operator[](std::size_t index) -> Health& { return values[1 - index]; }
    } permuted;

    std::array const recipients{ids[1], ids[0], ids[1], ids[1]};
    std::array const amounts{7, 4, 5, 12};
    auto const resolve{[&](auto& values) {
        std::uint32_t deaths{};
        apply_hull_damage(
            values, {type, recipients}, amounts, [&](std::size_t event, EntityId victim) {
                ++deaths;
                EXPECT_EQ(event, 2u);
                EXPECT_EQ(victim, ids[1]);
            });
        EXPECT_EQ(deaths, 1u);
    }};
    auto const healths{direct.healths(type)};
    resolve(healths);
    resolve(permuted);
    EXPECT_EQ(direct.health(ids[0]), Health{26});
    EXPECT_EQ(direct.health(ids[1]), Health{-2});
    EXPECT_EQ(permuted.values[1], direct.health(ids[0]));
    EXPECT_EQ(permuted.values[0], direct.health(ids[1]));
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
    tables.health(second) = Health{25};
    auto const* slot{&tables.health(second)};
    owners.remove(first);
    EXPECT_EQ(&tables.health(second), slot);
    EXPECT_FALSE(tables.contains(first));
    EXPECT_EQ(tables.healths(EntityType::Fighter).size(),
              entity_lifetime_capacities[EntityType::Fighter]);
    EXPECT_EQ(tables.health(second), Health{25});
    EXPECT_EQ(owners.ledger.team(first), Team::Red);
}

TEST(EntityTables, KeepsRetiredIdsInvalidAndOtherTypeHealthUnchanged) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 75)};
    auto const second{owners.spawn(EntityType::Fighter)};
    tables.health(first) = Health{0};
    EXPECT_TRUE(tables.contains(first));
    owners.remove(first);
    EXPECT_EQ(tables.health(capital), Health{75});
    EXPECT_FALSE(tables.contains(first));
    EXPECT_TRUE(tables.contains(second));
}

} // namespace ioj::sim::tests
