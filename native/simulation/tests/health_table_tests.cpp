#include "support/collision_agent_storage.h"
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/entities/entity_tables.h>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory_resource>

namespace ioj::sim::tests {
TEST(HealthTable, SeparatesFixedTypeRangesAndCopiesBulkValues) {
    CollisionAgentStorage owners;
    auto& health{owners.entity_tables};
    auto const capital{owners.spawn(EntityType::CapitalShip, {}, {}, 900)};
    std::array const fighters{owners.spawn(EntityType::Fighter), owners.spawn(EntityType::Fighter)};
    health.healths().scatter(EntityRuns{fighters}, std::array{Health{30}, Health{40}});
    std::array<Health, 2> copied;
    owners.access().gather_health(EntityRuns{fighters}, copied);
    EXPECT_EQ(copied, (std::array<Health, 2>{Health{30}, Health{40}}));
    EXPECT_EQ(std::as_const(health).health(capital).value(), 900);
}

TEST(HealthTable, DamageResolutionPreservesEventOrderWithPermutedStorage) {
    constexpr auto type{EntityType::Fighter};
    std::array const ids{EntityId{0, type}, EntityId{1, type}};
    DirectHealthTable direct{*std::pmr::get_default_resource()};
    direct.add_defaulted(type, ids);
    direct.scatter(EntityRuns{ids}, std::array{Health{30}, Health{10}});

    struct PermutedHealth {
        std::array<Health, 2> values{Health{10}, Health{30}};
        auto bind(EntityType) {
            return [this](EntityId id) -> Health& { return values[1 - id.index()]; };
        }
    } permuted;

    std::array const recipients{ids[1], ids[0], ids[1], ids[1]};
    std::array const amounts{7, 4, 5, 12};
    auto const resolve{[&](auto& storage) {
        std::uint32_t deaths{};
        apply_hull_damage(
            storage, {type, recipients}, amounts, [&](std::size_t event, EntityId victim) {
                ++deaths;
                EXPECT_EQ(event, 2u);
                EXPECT_EQ(victim, ids[1]);
            });
        EXPECT_EQ(deaths, 1u);
    }};
    resolve(direct);
    resolve(permuted);
    EXPECT_EQ(direct.get(ids[0]), Health{26});
    EXPECT_EQ(direct.get(ids[1]), Health{-2});
    EXPECT_EQ(permuted.values[1], direct.get(ids[0]));
    EXPECT_EQ(permuted.values[0], direct.get(ids[1]));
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
