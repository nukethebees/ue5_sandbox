#include "../support/collision_agent_storage.h"
#include "../support/simulation_test_support.h"
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/testing/structural_diff.h>

#include <algorithm>
#include <array>
#include <memory_resource>
#include <optional>
#include <vector>

namespace ioj::sim {
using ioj::testing::structurally_equal;
TEST(WorldlessSpaceGameSimulation, SpatialQueryResolvesLineOfSightBatches) {
    auto const config{tests::make_fixture()};
    FrameMemoryResource query_memory{64 * 1024};
    FrameScratchScope query_scope{query_memory};

    constexpr float distance{30000.f};
    std::vector<Vector3f> const locations{{{0.f, distance, 0.f}},
                                          {{0.f, -distance, 0.f}},
                                          {{distance, 0.f, 0.f}},
                                          {{-distance, 0.f, 0.f}}};
    tests::SimulationScenario data{tests::make_simulation_data(config)};
    data.runtime.column_launch_count = 0;
    for (auto const location : locations) {
        tests::add_capital_spawn(data, location, Team::White, 999.f, 999.f);
    }

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const& capitals{simulation.capital_ships()};
    auto const capital_ids{capitals.get_entities().entity_ids()};
    std::vector<EntityId> expected{};
    auto const location_count{static_cast<std::int32_t>(locations.size())};
    for (std::int32_t i{}; i < location_count; ++i) {
        expected.push_back(capital_ids[i]);
    }

    Vectors3f starts;
    Vectors3f ends;
    std::vector<EntityId> targets{};
    std::array<float, 3> const scales{0.5f, 1.f, 2.f};
    for (auto const scale : scales) {
        for (std::int32_t i{}; i < location_count; ++i) {
            starts.add(Vector3f{0.f, 0.f, 0.f});
            ends.add(locations[i] * scale);
            targets.push_back(expected[i]);
        }
    }

    std::vector<EntityId> results{};
    results.resize(static_cast<std::size_t>(ends.num()));
    simulation.spatial_query_manager().trace_line_of_sight(
        starts.const_view().resolve(), ends.const_view().resolve(), results, &query_memory);
    auto const count{static_cast<std::int32_t>(locations.size())};
    for (std::int32_t i{}; i < count; ++i) {
        SCOPED_TRACE(::testing::Message() << "index " << i);
        EXPECT_TRUE(!results[i].is_valid()) << "Half-distance trace misses";
        EXPECT_EQ(expected[i], results[i + count]) << "Ship trace resolves ID";
        EXPECT_EQ(expected[i], results[i + 2 * count]) << "Past-ship trace resolves ID";
    }

    std::vector<LineQueryResult> has_los{};
    has_los.resize(static_cast<std::size_t>(ends.num()));
    simulation.spatial_query_manager().has_line_of_sight_to_targets(
        Vector3f{0.f, 0.f, 0.f}, ends.const_view().resolve(), targets, has_los, &query_memory);
    auto expected_visibility{std::vector<LineQueryResult>(targets.size(), LineQueryResult{1})};
    EXPECT_PRED_FORMAT2(structurally_equal, expected_visibility, has_los)
        << "Clear or target hit has line of sight";
    for (std::int32_t i{}; i < count; ++i) {
        auto const other{expected[(i + 1) % count]};
        targets[i + count] = other;
        targets[i + 2 * count] = other;
    }

    simulation.spatial_query_manager().has_line_of_sight_to_targets(
        Vector3f{0.f, 0.f, 0.f}, ends.const_view().resolve(), targets, has_los, &query_memory);
    std::fill(expected_visibility.begin() + count, expected_visibility.end(), LineQueryResult{0});
    EXPECT_PRED_FORMAT2(structurally_equal, expected_visibility, has_los)
        << "Clear lines remain visible; other targets at or beyond a hit are blocked";
}

TEST(SpatialQueries, RetiredBoundsBlockTracesUntilNextRebuild) {
    tests::CollisionQueryFixture fixture;
    fixture.initialise_queries();
    auto& owners{fixture.owners};
    auto const near_id{owners.spawn(EntityType::CapitalShip, {50, 0, 0})};
    auto const far_id{owners.spawn(EntityType::CapitalShip, {250, 0, 0})};
    fixture.rebuild();
    owners.remove(near_id);
    owners.publish();
    auto const& queries{fixture.queries};

    Vectors3f starts;
    Vectors3f ends;
    starts.add({0, 0, 0});
    ends.add({300, 0, 0});
    auto const start{starts.const_view().resolve()};
    auto const end{ends.const_view().resolve()};
    TraceHits hits;
    hits.set_num(1);
    auto const expect_hit{[&](EntityId expected) {
        queries.trace_closest_lines(nullptr, {}, start, end, hits.view());
        EXPECT_EQ(hits.entities()[0], expected);
        queries.sweep_closest_aabbs(start, end, {5, 5, 5}, hits.view());
        EXPECT_EQ(hits.entities()[0], expected);
    }};
    expect_hit(near_id);
    fixture.rebuild();
    expect_hit(far_id);
}

TEST(SpatialQueries, CurrentMotionAndCompactedRowsPrecedeGridPublication) {
    tests::CollisionQueryFixture fixture;
    fixture.initialise_queries();
    auto& owners{fixture.owners};
    auto const removed{owners.spawn(EntityType::Fighter, {50, 0, 0})};
    auto const survivor{owners.spawn(EntityType::Fighter, {100, 0, 0})};
    fixture.rebuild();
    owners.remove(removed);
    owners.fighters.reserve(128);
    auto const spawned{owners.spawn(EntityType::Fighter, {200, 0, 0})};
    owners.entity_tables.motion(EntityType::Fighter).view_velocities().set(0, {1, 2, 3});
    owners.publish();

    auto const& queries{fixture.queries};
    auto const player{owners.player_spatial()};
    std::array<EntityId, 3> results{};
    ASSERT_EQ(queries.collect_non_team_entities_in_range(owners.entity_tables,
                                                         owners.player_spatial(),
                                                         owners.ledger,
                                                         {},
                                                         Team::Red,
                                                         300,
                                                         results),
              1u);
    EXPECT_EQ(results[0], survivor);
    ASSERT_EQ(queries.collect_entities_of_type_in_range(
                  owners.entity_tables, player, {}, EntityType::Fighter, 300, {}, results),
              1u);
    EXPECT_EQ(results[0], survivor);

    FrameMemoryResource scratch{4096};
    FrameScratchScope scope{scratch};
    Vectors3f locations;
    Vectors3f velocities;
    locations.set_num(2);
    velocities.set_num(2);
    gather_motion(owners.entity_tables,
                  player,
                  EntityRuns{std::array{survivor, spawned}},
                  locations.view().resolve(),
                  velocities.view().resolve());
    EXPECT_EQ(locations.const_view().resolve()[0], (Vector3f{100, 0, 0}));
    EXPECT_EQ(velocities.const_view().resolve()[0], (Vector3f{1, 2, 3}));
    EXPECT_EQ(locations.const_view().resolve()[1], (Vector3f{200, 0, 0}));

    fixture.rebuild();
    ASSERT_EQ(queries.collect_entities_of_type_in_range(
                  owners.entity_tables, player, {}, EntityType::Fighter, 300, survivor, results),
              1u);
    EXPECT_EQ(results[0], spawned);
}
}
