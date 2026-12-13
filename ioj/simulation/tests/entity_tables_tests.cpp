#include "support/collision_agent_storage.h"
#include "support/simulation_clock.h"
#include "support/simulation_test_data.h"
#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_query_scratch.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/motion_operations.h>
#include <ioj/sim/mines/mine_entities.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/testing/math_diff.h>
#include <ioj/testing/structural_diff.h>
#include <ioj/vectors3f.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace ioj::sim::tests {
using ioj::testing::structurally_equal;

TEST(EntityTypeRuns, GroupsWithoutChangingIdsAndOmitsEmptyIds) {
    std::array const ids{EntityId{3, EntityType::Fighter},
                         EntityId{},
                         EntityId{0, EntityType::PlayerShip},
                         EntityId{3, EntityType::Fighter}};
    auto const original{ids};
    std::array<std::uint32_t, ids.size()> order;
    std::array<EntityId, ids.size()> sorted;
    auto const batch{group_entity_ids(ids, sorted, order)};
    auto const runs{batch.populated()};
    EXPECT_EQ(ids, original);
    ASSERT_EQ(runs.size(), 2u);
    EXPECT_EQ(runs[0].type, EntityType::PlayerShip);
    EXPECT_EQ(runs[1].type, EntityType::Fighter);
    EXPECT_EQ(runs[1].offset, 1u);
    EXPECT_EQ(runs[1].ids.size(), 2u);
    auto const direct{EntityRuns{sorted}};
    EXPECT_TRUE(std::ranges::equal(runs, direct.populated(), [](auto const& a, auto const& b) {
        return a.type == b.type && std::ranges::equal(a.ids, b.ids);
    }));
    EXPECT_EQ(group_entity_ids({}, {}, {}).populated().size(), 0u);
#ifndef NDEBUG
    std::array const malformed{EntityId::from_raw(0x06000000)};
    EXPECT_DEATH((void)EntityRuns{malformed}, "EntityRuns::capacity");
#endif
}

TEST(EntityTables, ResolvesArbitraryIdsInCallerOrder) {
    CollisionAgentStorage owners;
    auto const fighter{owners.spawn(EntityType::Fighter, {1, 0, 0})};
    auto const retired{owners.spawn(EntityType::Fighter)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {2, 0, 0})};
    owners.remove(retired);
    std::array const ids{fighter, EntityId{}, capital, fighter, retired};
    std::array<std::uint32_t, ids.size()> order;
    std::array<EntityId, ids.size()> sorted;
    Vectors3f locations;
    locations.set_num(ids.size());
    gather_motion(owners.entity_tables,
                  owners.player_spatial(),
                  group_entity_ids(ids, sorted, order),
                  locations.view().resolve());
    EXPECT_TRUE(
        std::ranges::equal(locations.const_view().xs(), std::array{1.f, 0.f, 2.f, 1.f, 0.f}));
}

TEST(EntityTables, ResolvesTypeRunsAndPreservesDuplicateAndMissingSlots) {
    CollisionAgentStorage owners;
    auto const first{owners.spawn(EntityType::Fighter, {1, 0, 0})};
    auto const second{owners.spawn(EntityType::Fighter, {2, 0, 0})};
    auto const capital{owners.spawn(EntityType::CapitalShip, {3, 0, 0})};
    std::array const ids{
        capital, first, second, second, EntityId{100, EntityType::Fighter}, EntityId{}};
    Vectors3f locations;
    locations.set_num(ids.size());
    gather_motion(
        owners.entity_tables, owners.player_spatial(), EntityRuns{ids}, locations.view().resolve());
    EXPECT_TRUE(
        std::ranges::equal(locations.const_view().xs(), std::array{3.f, 1.f, 2.f, 2.f, 0.f, 0.f}));
    gather_motion(owners.entity_tables, owners.player_spatial(), EntityRuns{{}}, {});
}

TEST(EntityTables, RetirementAndReorderingCannotAliasStableIdentity) {
    CollisionAgentStorage owners;
    auto const retired{owners.spawn(EntityType::Fighter)};
    auto const second{owners.spawn(EntityType::Fighter)};
    auto const third{owners.spawn(EntityType::Fighter)};
    owners.remove(retired);
    EXPECT_FALSE(owners.entity_tables.contains(retired));
    EXPECT_TRUE(owners.entity_tables.contains(second));
    EXPECT_TRUE(owners.entity_tables.contains(third));
}

TEST(EntityMotion, CopiesMixedTypesAndReportsMissingEntitiesWithoutChangingIds) {
    CollisionAgentStorage owners;
    auto const fighter{owners.spawn(EntityType::Fighter, {{10, 20, 30}}, {}, 80, Team::Blue)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {{40, 50, 60}}, {}, 95, Team::Red)};
    auto const player{owners.spawn(EntityType::PlayerShip, {{70, 80, 90}})};
    auto const dead{owners.spawn(EntityType::Fighter)};
    owners.remove(dead);
    owners.entity_tables.motion(EntityType::Fighter).view_velocities().set(0, {{1, 2, 3}});
    owners.player_velocity = {4, 5, 6};
    owners.publish();
    std::array ids{
        fighter, EntityId{}, capital, fighter, EntityId{99, EntityType::Fighter}, player, dead};
    auto const original{ids};
    Vectors3f locations;
    Vectors3f velocities;
    locations.set_num(static_cast<std::uint32_t>(ids.size()));
    velocities.set_num(locations.num());
    FrameMemoryResource scratch{4096};
    EntityQueryScratch query{&scratch};
    auto const batch{query.prepare(ids)};
    std::array<Health, ids.size()> health;
    gather_health(owners.entity_tables, batch, health);
    EXPECT_EQ(health[0], Health{80});
    EXPECT_EQ(health[1], Health{});
    EXPECT_EQ(health[2], Health{95});
    EXPECT_EQ(health[3], Health{80});
    EXPECT_EQ(health[4], Health{});
    EXPECT_EQ(health[5], Health{100});
    gather_motion(owners.entity_tables, owners.player_spatial(), batch, locations.view().resolve());
    EXPECT_EQ(ids, original);
    std::array<std::uint8_t, ids.size()> found;
    gather_motion(owners.entity_tables,
                  owners.player_spatial(),
                  batch,
                  locations.view().resolve(),
                  velocities.view().resolve(),
                  found);
    std::array expected_validity{true, false, true, true, false, true, false};
    std::vector<Vector3f> expected_locations{
        {10, 20, 30}, {}, {40, 50, 60}, {10, 20, 30}, {}, {70, 80, 90}, {}};
    std::vector<Vector3f> expected_velocities{{1, 2, 3}, {}, {}, {1, 2, 3}, {}, {4, 5, 6}, {}};
    auto const expect_motion{[&] {
        std::array<bool, ids.size()> validity;
        std::ranges::copy(found, validity.begin());
        EXPECT_PRED_FORMAT2(structurally_equal, original, ids);
        EXPECT_PRED_FORMAT2(structurally_equal, expected_validity, validity);
        EXPECT_PRED_FORMAT2(
            structurally_equal, expected_locations, copy_vectors(locations.const_view()));
        EXPECT_PRED_FORMAT2(
            structurally_equal, expected_velocities, copy_vectors(velocities.const_view()));
    }};
    expect_motion();

    owners.remove(fighter);
    owners.publish();
    gather_motion(owners.entity_tables,
                  owners.player_spatial(),
                  batch,
                  locations.view().resolve(),
                  velocities.view().resolve(),
                  found);
    expected_validity[0] = false;
    expected_validity[3] = false;
    expected_locations[0] = {};
    expected_locations[3] = {};
    expected_velocities[0] = {};
    expected_velocities[3] = {};
    expect_motion();
}

TEST(EntityTables, IntegratesAllMotionBlocksAfterMixedSpawnsAndCompaction) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto const first{owners.spawn(EntityType::Fighter)};
    auto& memory{*std::pmr::get_default_resource()};
    Missiles missiles{memory, {}, owners.clock};
    missiles.request_launch({}, {1, 0, 0}, first);
    missiles.commit_launches(owners.ledger, tables);
    auto const missile{missiles.entities().entity_ids().front()};
    auto const second{owners.spawn(EntityType::Fighter)};
    auto const third{owners.spawn(EntityType::Fighter)};
    auto const fourth{owners.spawn(EntityType::Fighter)};
    auto const fifth{owners.spawn(EntityType::Fighter)};
    tables.remove_fighters(owners.fighters, std::array{first, third}, memory);
    auto const added{owners.spawn(EntityType::Fighter)};

    std::array const ids{fourth, missile, added, second, fifth, fourth};
    Vectors3f positions;
    Vectors3f speeds;
    auto const count{ids.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        positions.add({static_cast<float>(i), 0, 0});
        speeds.add({2, 0, 0});
    }
    FrameMemoryResource scratch{4096};
    EntityQueryScratch query{&scratch};
    tables.scatter_motion(
        query.prepare(ids), positions.const_view().resolve(), speeds.const_view().resolve());
    std::uint32_t processed{};
    tables.for_each_motion([&](auto columns) {
        processed += columns.num();
        integrate_motion(columns, 0.5f);
    });
    EXPECT_EQ(processed, 5u);
    EXPECT_FALSE(tables.contains(first));
    EXPECT_FALSE(tables.contains(third));
    EXPECT_EQ(tables.location(fourth).x(), 6.f);
    EXPECT_EQ(tables.location(missile).x(), 2.f);
    EXPECT_EQ(tables.location(added).x(), 3.f);
    EXPECT_EQ(tables.location(second).x(), 4.f);
    EXPECT_EQ(tables.location(fifth).x(), 5.f);
    EXPECT_TRUE(tables.healths(EntityType::Missile).empty());
    EXPECT_TRUE(tables.teams(EntityType::Missile).empty());
    EXPECT_TRUE(tables.healths(EntityType::Mine).empty());
    EXPECT_TRUE(tables.teams(EntityType::Mine).empty());
}

TEST(EntityTables, MixedRunsConstructSupportedPropertiesAndRemoveById) {
    CollisionAgentStorage owners;
    auto& tables{owners.entity_tables};
    auto& memory{*std::pmr::get_default_resource()};
    MineEntities mines{memory};
    MissileEntities missiles{memory};
    std::array<EntityId, 2> fighters;
    EntityId turret;
    owners.ledger.record_spawns(tables.teams(),
                                EntityType::Fighter,
                                std::array{Team::Green, Team::Blue},
                                Health{1},
                                fighters);
    owners.ledger.record_spawns(
        tables.teams(), EntityType::Turret, Team::Red, Health{1}, {&turret, 1});
    owners.turrets.add_defaulted(1);
    owners.turrets.view().entity_ids()[0] = turret;
    owners.fighters.add_defaulted(2);
    std::ranges::copy(fighters, owners.fighters.view().entity_ids().begin());
    std::array const ids{fighters[1], turret, fighters[0]};
    FrameMemoryResource scratch{4096};
    EntityQueryScratch query{&scratch};
    auto const batch{query.prepare(ids)};
    tables.add_defaulted(batch);
    EXPECT_EQ(tables.health(fighters[1]), Health{});
    tables.scatter_health(batch, std::array{Health{20}, Health{30}, Health{40}});
    Quaternion4fs rotations;
    rotations.add({1, 0, 0, 0});
    rotations.add({0, 1, 0, 0});
    rotations.add({0, 0, 1, 0});
    tables.scatter_orientations(batch, rotations.const_view().resolve());
    std::array<Health, 3> health;
    std::array const teams{tables.teams(EntityType::Fighter)[1],
                           tables.teams(EntityType::Turret)[0],
                           tables.teams(EntityType::Fighter)[0]};
    gather_health(owners.entity_tables, batch, health);
    EXPECT_EQ(health, (std::array{Health{20}, Health{30}, Health{40}}));
    EXPECT_EQ(teams, (std::array{Team::Blue, Team::Red, Team::Green}));

    std::array const victims{turret, fighters[0]};
    tables.remove(EntityRuns{victims},
                  owners.fighters,
                  owners.capitals,
                  owners.turrets,
                  missiles,
                  mines,
                  memory);
    gather_orientations(
        owners.entity_tables, owners.player_spatial(), batch, rotations.view().resolve());
    EXPECT_EQ(rotations.const_view().resolve()[0].x(), 1.f);
    EXPECT_EQ(tables.health(fighters[1]), Health{20});
    EXPECT_EQ(owners.fighters.const_view().entity_ids()[0], fighters[1]);
    EXPECT_FALSE(tables.contains(turret));
    EXPECT_FALSE(tables.contains(fighters[0]));
}

TEST(EntityTables, ResolutionHealthChangesBeforeRetirement) {
    FrameMemoryResource scratch{4096};
    FrameScratchScope scratch_scope{scratch};
    CollisionAgentStorage owners;
    auto const id{owners.spawn(EntityType::Fighter, {{10, 0, 0}})};
    owners.publish();
    advance_to(owners.clock, SimulationPhase::Resolution);
    owners.set(id, {{20, 0, 0}}, {}, 0);
    EXPECT_EQ(owners.entity_tables.health(id).value(), 0);
    EXPECT_TRUE(owners.entity_tables.contains(id));
    owners.remove(id);
    owners.publish();
    EXPECT_FALSE(owners.entity_tables.contains(id));
    EXPECT_TRUE(owners.ledger.is_valid_unique_id(id));
}

} // namespace ioj::sim::tests
