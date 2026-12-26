#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_views.h>
#include <ioj/vectors3f.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace ioj::sim::tests {
void initialise_fighter_row(EntityTables& tables, std::uint32_t row, Vector3f location) {
    auto& motion{tables.motion(EntityType::Fighter)};
    locations(motion).set(row, location);
    velocities(motion).set(row, Vector3f{});

    auto& turning{tables.turning(EntityType::Fighter)};
    current(turning).set(row, Quaternion4f{});
    desired(turning).set(row, Quaternion4f{});
    turning.fractions()[row] = 0.f;
}

TEST(EntityTables, ResolvesArbitraryIdsInCallerOrder) {
    using enum EntityType;
    EntityTables tables;
    tables.append(Fighter, 0, 2, Health{10});
    tables.append(CapitalShip, 0, 1, Health{20});
    constexpr EntityId fighter{0, Fighter};
    constexpr EntityId retired{1, Fighter};
    constexpr EntityId capital{0, CapitalShip};
    tables.remove({&retired, 1});

    constexpr Vector3f position{1, 2, 3};
    constexpr Vector3f velocity{4, 5, 6};
    constexpr Vector3f stationary{7, 8, 9};
    initialise_fighter_row(tables, 0, position);
    velocities(tables.motion(Fighter)).set(0, velocity);
    tables.locations(CapitalShip).set(0, stationary);
    tables.orientations(CapitalShip).set(0, Quaternion4f{});

    constexpr std::array ids{fighter, EntityId{}, capital, fighter, retired};
    constexpr std::uint32_t count{ids.size()};
    std::array<std::uint32_t, count> order;
    std::array<EntityId, count> sorted;
    std::array<std::uint8_t, count> found;
    found.fill(2);
    Vectors3f locations;
    Vectors3f velocities;
    locations.reserve(count);
    velocities.reserve(count);
    locations.unchecked_add_uninitialised(count);
    velocities.unchecked_add_uninitialised(count);

    auto const output{vectors(locations)};
    auto const speeds{vectors(velocities)};
    for (std::uint32_t i{}; i < count; ++i) {
        output.set(i, Vector3f{-1, -1, -1});
        speeds.set(i, Vector3f{-1, -1, -1});
    }

    gather_motion(tables, group_entity_ids(ids, sorted, order), output, speeds, found);

    constexpr Vector3f zero{};
    constexpr std::array expected_locations{position, zero, stationary, position, zero};
    constexpr std::array expected_velocities{velocity, zero, zero, velocity, zero};
    EXPECT_EQ(found, (std::array<std::uint8_t, count>{1, 0, 1, 1, 0}));
    for (std::uint32_t i{}; i < count; ++i) {
        EXPECT_EQ(output[i], expected_locations[i]);
        EXPECT_EQ(speeds[i], expected_velocities[i]);
    }

    gather_motion(tables, EntityRuns{sorted}, output);

    constexpr std::array grouped{stationary, position, position, zero, zero};
    for (std::uint32_t i{}; i < count; ++i) {
        EXPECT_EQ(output[i], grouped[i]);
    }
}

TEST(EntityTables, AvailabilityTracksIssuedIdsAcrossDenseRemoval) {
    using enum EntityType;
    EntityTables tables;
    EntityLedger ledger;
    EXPECT_EQ(tables.available(Fighter, ledger), 500'000u);
    EXPECT_EQ(tables.available(CapitalShip, ledger), 200'000u);

    constexpr std::uint32_t count{2};
    std::array<EntityId, count> fighters;
    ledger.record_spawns(tables.teams(), Fighter, Team::Blue, fighters);
    EXPECT_EQ(tables.available(Fighter, ledger), 499'998u);

    tables.append(Fighter, fighters.front().index(), count, Health{10});
    initialise_fighter_row(tables, 0, {});
    initialise_fighter_row(tables, 1, {});
    ASSERT_TRUE(std::ranges::equal(tables.ids(Fighter), fighters));
    EXPECT_EQ(tables.available(Fighter, ledger), 499'998u);

    tables.remove(fighters);
    EXPECT_TRUE(tables.ids(Fighter).empty());
    EXPECT_EQ(tables.available(Fighter, ledger), 499'998u);
    EXPECT_EQ(tables.available(CapitalShip, ledger), 200'000u);
}

TEST(EntityTables, GrowsEntityTypesIndependently) {
    using enum EntityType;
    EntityTables tables;
    tables.append(Fighter, 0, 1, Health{10});
    initialise_fighter_row(tables, 0, Vector3f{1, 2, 3});
    desired(tables.turning(Fighter)).set(0, Quaternion4f{0, 1, 0, 0});

    tables.append(Missile, 0, 1);
    tables.locations(Missile).set(0, Vector3f{4, 5, 6});
    velocities(tables.motion(Missile)).set(0, Vector3f{7, 8, 9});
    tables.orientations(Missile).set(0, Quaternion4f{});

    constexpr std::uint32_t batch{memory::commitment_granularity / sizeof(float)};
    tables.append(Fighter, 1, batch, Health{20});
    constexpr Vector3f last_fighter{10, 11, 12};
    initialise_fighter_row(tables, batch, last_fighter);
    ASSERT_EQ(tables.ids(Missile).size(), 1u);
    tables.append(Missile, 1, 1);
    constexpr Vector3f second_missile{13, 14, 15};
    tables.locations(Missile).set(1, second_missile);
    velocities(tables.motion(Missile)).set(1, Vector3f{});
    tables.orientations(Missile).set(1, Quaternion4f{});

    auto const fighters{tables.ids(Fighter)};
    auto const rows{tables.rows(Fighter)};
    ASSERT_EQ(fighters.size(), batch + 1);
    ASSERT_EQ(tables.motion(Fighter).size(), fighters.size());
    ASSERT_EQ(tables.turning(Fighter).size(), fighters.size());
    EXPECT_EQ(tables.locations(Fighter)[0], (Vector3f{1, 2, 3}));
    EXPECT_EQ(desired(tables.turning(Fighter)).ys()[0], 1.f);
    EXPECT_EQ(tables.locations(Fighter)[batch], last_fighter);
    for (std::uint32_t i{}; i <= batch; ++i) {
        ASSERT_EQ(fighters[i], (EntityId{i, Fighter}));
        ASSERT_EQ(rows[fighters[i].index()], i);
    }

    auto const missiles{tables.ids(Missile)};
    ASSERT_EQ(missiles.size(), 2u);
    ASSERT_EQ(tables.motion(Missile).size(), missiles.size());
    ASSERT_EQ(tables.orientations(Missile).size(), missiles.size());
    EXPECT_EQ(missiles[0], (EntityId{0, Missile}));
    EXPECT_EQ(missiles[1], (EntityId{1, Missile}));
    EXPECT_EQ(tables.rows(Missile)[0], 0u);
    EXPECT_EQ(tables.rows(Missile)[1], 1u);
    EXPECT_EQ(tables.locations(Missile)[0], (Vector3f{4, 5, 6}));
    EXPECT_EQ(velocities(tables.motion(Missile))[0], (Vector3f{7, 8, 9}));
    EXPECT_EQ(tables.orientations(Missile).ws()[0], 1.f);
    EXPECT_EQ(tables.locations(Missile)[1], second_missile);
}

TEST(EntityTables, RepairsDenseRowsAfterSwapRemoval) {
    using enum EntityType;
    EntityTables tables;
    tables.append(Fighter, 0, 5, Health{10});
    initialise_fighter_row(tables, 2, Vector3f{-1, -2, -3});
    initialise_fighter_row(tables, 3, Vector3f{1, 2, 3});
    initialise_fighter_row(tables, 4, Vector3f{4, 5, 6});
    velocities(tables.motion(Fighter)).set(3, Vector3f{4, 5, 6});
    tables.orientations(Fighter).set(3, Quaternion4f{1, 0, 0, 0});
    desired(tables.turning(Fighter)).set(3, Quaternion4f{0, 0, 1, 0});
    tables.turning(Fighter).fractions()[3] = 0.5f;

    tables.append(Turret, 0, 1, Health{20});
    tables.locations(Turret).set(0, Vector3f{7, 8, 9});
    tables.orientations(Turret).set(0, Quaternion4f{});

    // Row 1 receives fighter 4, then fighter 3. Fighter 2 is now the tail.
    constexpr std::array victims{EntityId{1, Fighter}, EntityId{4, Fighter}, EntityId{2, Fighter}};
    tables.remove(victims);
    tables.append(Fighter, 5, 1, Health{30});
    constexpr Vector3f replacement{10, 11, 12};
    initialise_fighter_row(tables, 2, replacement);

    constexpr std::array survivors{
        EntityId{0, Fighter}, EntityId{3, Fighter}, EntityId{5, Fighter}};
    ASSERT_TRUE(std::ranges::equal(tables.ids(Fighter), survivors));
    auto const rows{tables.rows(Fighter)};
    EXPECT_EQ(rows[0], 0u);
    EXPECT_EQ(rows[3], 1u);
    EXPECT_EQ(rows[5], 2u);
    for (auto const id : victims) {
        EXPECT_EQ(rows[id.index()], EntityTables::missing_row);
    }

    auto const& motion{tables.motion(Fighter)};
    auto const& turning{tables.turning(Fighter)};
    ASSERT_EQ(motion.size(), survivors.size());
    ASSERT_EQ(turning.size(), survivors.size());
    EXPECT_EQ(locations(motion)[1], (Vector3f{1, 2, 3}));
    EXPECT_EQ(velocities(motion)[1], (Vector3f{4, 5, 6}));
    EXPECT_EQ(current(turning).xs()[1], 1.f);
    EXPECT_EQ(desired(turning).zs()[1], 1.f);
    EXPECT_EQ(turning.fractions()[1], 0.5f);
    EXPECT_EQ(locations(motion)[2], replacement);

    ASSERT_EQ(tables.ids(Turret).size(), 1u);
    EXPECT_EQ(tables.ids(Turret)[0], (EntityId{0, Turret}));
    EXPECT_EQ(tables.rows(Turret)[0], 0u);
    EXPECT_EQ(tables.locations(Turret)[0], (Vector3f{7, 8, 9}));
    EXPECT_EQ(tables.orientations(Turret).ws()[0], 1.f);
}

} // namespace ioj::sim::tests
