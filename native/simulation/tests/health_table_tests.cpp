#include "support/collision_agent_storage.h"
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory_resource>

namespace ioj::sim::tests {
TEST(HealthTable, SeparatesFixedTypeRangesAndCopiesBulkValues) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 900)};
    std::array const fighters{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    health.healths().scatter(fighters, std::array{Health{30}, Health{40}});
    std::array<Health, 2> copied;
    health.healths().gather(fighters, copied);
    EXPECT_EQ(copied, (std::array<Health, 2>{Health{30}, Health{40}}));
    EXPECT_EQ(std::as_const(health).health(capital).value(), 900);
}

TEST(HealthTable, SameIdConsumerReadsDirectAndPermutedStorage) {
    auto& memory{*std::pmr::get_default_resource()};
    constexpr auto type{EntityType::Fighter};
    std::array const ids{EntityId{0, type}, EntityId{1, type}, EntityId{2, type}};
    DirectHealthTable direct{memory};
    direct.append(type, ids, std::array{Health{10}, Health{30}, Health{20}});
    struct PermutedHealth {
        std::array<Health, 3> values;
        auto get(EntityId id) const -> Health { return values[2 - id.index()]; }
    };
    PermutedHealth const permuted{{Health{20}, Health{30}, Health{10}}};
    auto const weakest{[&](auto const& table) {
        return std::ranges::min(ids, {}, [&](EntityId id) { return table.get(id).value(); });
    }};
    EXPECT_EQ(weakest(direct), ids[0]);
    EXPECT_EQ(weakest(permuted), ids[0]);
}

TEST(HealthTable, WritesHealthDirectlyThroughBorrowedViews) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    std::array const ids{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    auto& view{health.healths()};
    auto const& read{std::as_const(health).healths()};

    view.get(ids[0]) = Health{100};
    view.get(ids[1]) = Health{80};
    EXPECT_EQ(read.get(ids[0]).value(), 100);
    EXPECT_EQ(read.get(ids[1]).value(), 80);

    view.get(ids[1]) = Health{60};
    EXPECT_EQ(read.get(ids[1]).value(), 60);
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
    EXPECT_EQ(tables.healths().columns(EntityType::Fighter).size(), 2u);
    EXPECT_EQ(tables.health(second), Health{25});
    EXPECT_EQ(tables.team(first), Team::Red);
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
