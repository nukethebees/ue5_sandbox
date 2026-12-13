#include "support/collision_agent_storage.h"
#include "support/simulation_clock.h"
#include "support/simulation_test_data.h"
#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_tables.h>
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
    EXPECT_EQ(runs[1].rows, (IndexSpan{1, 2}));
    auto const direct{EntityRuns{sorted}};
    EXPECT_TRUE(std::ranges::equal(runs, direct.populated()));
    EXPECT_EQ(group_entity_ids({}, {}, {}).populated().size(), 0u);
#ifndef NDEBUG
    std::array const malformed{EntityId::from_raw(0x06000000)};
    EXPECT_DEATH((void)EntityRuns{malformed}, "EntityRuns::capacity");
#endif
}

TEST(EntityTables, SpawnHealthControlsEligibilityUntilCompaction) {
    EntityTables tables;
    auto& shared{tables.shared};
    std::array const ids{EntityId{0, EntityType::Fighter}, EntityId{1, EntityType::Fighter}};
    FighterEntityData fighters;
    fighters.set_num(2);
    auto const added{shared.insert_fighters(ids, fighters)};
    EntityTables::initialise_health(added.health.healths(),
                                    std::array{Health{0}, Health{100}},
                                    shared.fighter_lookup.view().fighters());
    EXPECT_EQ(fighters.num(), 2u);
    EXPECT_FALSE(tables.contains(ids[0]));
    EXPECT_TRUE(tables.contains(ids[1]));
    shared.retire_fighters(fighters, std::array{0u}, *std::pmr::get_default_resource());
    EXPECT_EQ(fighters.num(), 1u);
    EXPECT_EQ(shared.fighter_lookup.const_view().fighters()[1].index(), 0u);
    shared.retire_fighters(fighters, std::array{0u}, *std::pmr::get_default_resource());
    EXPECT_EQ(fighters.num(), 0u);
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
    owners.access().gather_motion(group_entity_ids(ids, sorted, order), locations.view().resolve());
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
    owners.access().gather_motion(EntityRuns{ids}, locations.view().resolve());
    EXPECT_TRUE(
        std::ranges::equal(locations.const_view().xs(), std::array{3.f, 1.f, 2.f, 2.f, 0.f, 0.f}));
    owners.access().gather_motion(EntityRuns{{}}, {});
}

TEST(EntityTables, RetirementAndReorderingCannotAliasStableIdentity) {
    CollisionAgentStorage owners;
    auto const retired{owners.spawn(EntityType::Fighter)};
    auto const second{owners.spawn(EntityType::Fighter)};
    auto const third{owners.spawn(EntityType::Fighter)};
    owners.remove(retired);
    auto const rows{owners.entity_tables.shared.fighter_lookup.const_view().fighters()};
    EXPECT_FALSE(rows[retired.index()].is_valid());
    EXPECT_EQ(rows[second.index()].index(), 1u);
    EXPECT_EQ(rows[third.index()].index(), 0u);
}

TEST(EntityMotion, CopiesMixedTypesAndReportsMissingEntitiesWithoutChangingIds) {
    CollisionAgentStorage owners;
    auto const fighter{owners.spawn(EntityType::Fighter, {{10, 20, 30}}, {}, 80, Team::Blue)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {{40, 50, 60}}, {}, 95, Team::Red)};
    auto const player{owners.spawn(EntityType::PlayerShip, {{70, 80, 90}})};
    auto const dead{owners.spawn(EntityType::Fighter, {}, {}, 0)};
    owners.entity_tables.shared.motion.view().view_velocities().set(0, {{1, 2, 3}});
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
    owners.access().gather_motion(batch, locations.view().resolve());
    EXPECT_EQ(ids, original);
    std::array<std::uint8_t, ids.size()> found;
    owners.access().gather_motion(
        batch, locations.view().resolve(), velocities.view().resolve(), found);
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
    owners.access().gather_motion(
        batch, locations.view().resolve(), velocities.view().resolve(), found);
    expected_validity[0] = false;
    expected_validity[3] = false;
    expected_locations[0] = {};
    expected_locations[3] = {};
    expected_velocities[0] = {};
    expected_velocities[3] = {};
    expect_motion();
}

TEST(EntityTables, ResolutionHealthChangesBeforeRowsRetire) {
    FrameMemoryResource scratch{4096};
    FrameScratchScope scratch_scope{scratch};
    CollisionAgentStorage owners;
    auto const id{owners.spawn(EntityType::Fighter, {{10, 0, 0}})};
    owners.publish();
    advance_to(owners.clock, SimulationPhase::Resolution);
    owners.set(id, {{20, 0, 0}}, {}, 0);
    EXPECT_EQ(owners.entity_tables.health_view(EntityType::Fighter).health(id).value(), 0);
    EXPECT_TRUE(owners.entity_tables.contains(id));
    owners.remove(id);
    owners.publish();
    EXPECT_FALSE(owners.entity_tables.contains(id));
    EXPECT_TRUE(owners.ledger.is_valid_unique_id(id));
}

} // namespace ioj::sim::tests
