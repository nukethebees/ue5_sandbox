#include <ioj/column_math.h>
#include <ioj/math_types.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/vectors3f.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace ioj::sim::tests {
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
    set_vector(tables.locations(Fighter), 0, position);
    set_vector(tables.motion(Fighter).velocities(), 0, velocity);
    set_vector(tables.locations(CapitalShip), 0, stationary);

    constexpr std::array ids{fighter, EntityId{}, capital, fighter, retired};
    constexpr std::uint32_t count{ids.size()};
    std::array<std::uint32_t, count> order;
    std::array<EntityId, count> sorted;
    std::array<std::uint8_t, count> found;
    found.fill(2);
    Vectors3f locations{count, 0};
    Vectors3f velocities{count, 0};
    locations.reserve(count);
    velocities.reserve(count);
    auto const output{locations.unchecked_add_uninitialised(count)};
    auto const speeds{velocities.unchecked_add_uninitialised(count)};
    for (std::uint32_t i{}; i < count; ++i) {
        set_vector(output, i, -1, -1, -1);
        set_vector(speeds, i, -1, -1, -1);
    }

    gather_motion(tables, group_entity_ids(ids, sorted, order), output, speeds, found);

    constexpr Vector3f zero{};
    constexpr std::array expected_locations{position, zero, stationary, position, zero};
    constexpr std::array expected_velocities{velocity, zero, zero, velocity, zero};
    EXPECT_EQ(found, (std::array<std::uint8_t, count>{1, 0, 1, 1, 0}));
    for (std::uint32_t i{}; i < count; ++i) {
        EXPECT_EQ(vector_at(output, i), expected_locations[i]);
        EXPECT_EQ(vector_at(speeds, i), expected_velocities[i]);
    }

    gather_motion(tables, EntityRuns{sorted}, output);

    constexpr std::array grouped{stationary, position, position, zero, zero};
    for (std::uint32_t i{}; i < count; ++i) {
        EXPECT_EQ(vector_at(output, i), grouped[i]);
    }
}

TEST(EntityTables, GrowsEntityTypesIndependently) {
    using enum EntityType;
    EntityTables tables;
    tables.append(Fighter, 0, 1, Health{10});
    set_vector(tables.locations(Fighter), 0, 1, 2, 3);
    tables.turning(Fighter).desired().ys()[0] = 1.f;

    tables.append(Missile, 0, 1);
    set_vector(tables.locations(Missile), 0, 4, 5, 6);
    set_vector(tables.motion(Missile).velocities(), 0, 7, 8, 9);
    tables.orientations(Missile).ws()[0] = 1.f;

    constexpr std::uint32_t batch{memory::commitment_granularity / sizeof(float)};
    tables.append(Fighter, 1, batch, Health{20});
    ASSERT_EQ(tables.ids(Missile).size(), 1u);
    tables.append(Missile, 1, 1);

    auto const fighters{tables.ids(Fighter)};
    auto const rows{tables.rows(Fighter)};
    ASSERT_EQ(fighters.size(), batch + 1);
    ASSERT_EQ(tables.motion(Fighter).size(), fighters.size());
    ASSERT_EQ(tables.turning(Fighter).size(), fighters.size());
    EXPECT_EQ(vector_at(tables.locations(Fighter), 0), (Vector3f{1, 2, 3}));
    EXPECT_EQ(tables.turning(Fighter).desired().ys()[0], 1.f);
    EXPECT_EQ(vector_at(tables.locations(Fighter), batch), Vector3f{});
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
    EXPECT_EQ(vector_at(tables.locations(Missile), 0), (Vector3f{4, 5, 6}));
    EXPECT_EQ(vector_at(tables.motion(Missile).velocities(), 0), (Vector3f{7, 8, 9}));
    EXPECT_EQ(tables.orientations(Missile).ws()[0], 1.f);
    EXPECT_EQ(vector_at(tables.locations(Missile), 1), Vector3f{});
}

TEST(EntityTables, RepairsDenseRowsAfterSwapRemoval) {
    using enum EntityType;
    EntityTables tables;
    tables.append(Fighter, 0, 5, Health{10});
    set_vector(tables.locations(Fighter), 2, -1, -2, -3);
    set_vector(tables.locations(Fighter), 3, 1, 2, 3);
    set_vector(tables.motion(Fighter).velocities(), 3, 4, 5, 6);
    tables.orientations(Fighter).xs()[3] = 1.f;
    tables.turning(Fighter).desired().zs()[3] = 1.f;
    tables.turning(Fighter).fractions()[3] = 0.5f;

    tables.append(Turret, 0, 1, Health{20});
    set_vector(tables.locations(Turret), 0, 7, 8, 9);
    tables.orientations(Turret).ws()[0] = 1.f;

    // Row 1 receives fighter 4, then fighter 3. Fighter 2 is now the tail.
    constexpr std::array victims{EntityId{1, Fighter}, EntityId{4, Fighter}, EntityId{2, Fighter}};
    tables.remove(victims);
    tables.append(Fighter, 5, 1, Health{30});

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

    auto const motion{tables.motion(Fighter)};
    auto const turning{tables.turning(Fighter)};
    ASSERT_EQ(motion.size(), survivors.size());
    ASSERT_EQ(turning.size(), survivors.size());
    EXPECT_EQ(vector_at(motion.locations(), 1), (Vector3f{1, 2, 3}));
    EXPECT_EQ(vector_at(motion.velocities(), 1), (Vector3f{4, 5, 6}));
    EXPECT_EQ(turning.current().xs()[1], 1.f);
    EXPECT_EQ(turning.desired().zs()[1], 1.f);
    EXPECT_EQ(turning.fractions()[1], 0.5f);
    EXPECT_EQ(vector_at(motion.locations(), 2), Vector3f{});

    ASSERT_EQ(tables.ids(Turret).size(), 1u);
    EXPECT_EQ(tables.ids(Turret)[0], (EntityId{0, Turret}));
    EXPECT_EQ(tables.rows(Turret)[0], 0u);
    EXPECT_EQ(vector_at(tables.locations(Turret), 0), (Vector3f{7, 8, 9}));
    EXPECT_EQ(tables.orientations(Turret).ws()[0], 1.f);
}

} // namespace ioj::sim::tests
