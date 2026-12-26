#include "../support/collision_agent_storage.h"
#include <ioj/frame_array.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/collision_data.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_views.h>
#include <ioj/vectors3f.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ioj::sim {
namespace {
CellCoord const grid_dims{400, 400, 5};
Vector3f const cell_dims{{5000.f, 5000.f, 20000.f}};
CellCoord const trace_grid_dims{8, 8, 8};
Vector3f const trace_cell_dims{{100.f, 100.f, 100.f}};
constexpr float hit_location_tolerance{0.001f};

struct TraceFixture {
    TraceFixture(std::span<Vector3f const> const locations,
                 EntityAABBs const& bounds,
                 CellCoord const fixture_grid_dims = trace_grid_dims,
                 Vector3f const fixture_cell_dims = trace_cell_dims,
                 std::span<EntityType const> const fixture_entity_types = {},
                 Rotator3f const rotation = Rotator3f{})
        : queries{ValidCollisionGridSpec::make({fixture_grid_dims, fixture_cell_dims}), bounds} {
        auto const count{static_cast<std::int32_t>(locations.size())};
        assert(fixture_entity_types.empty() ||
               static_cast<std::int32_t>(fixture_entity_types.size()) == count);
        handles.reserve(static_cast<std::size_t>(count));
        for (std::int32_t i{}; i < count; ++i) {
            auto const type{fixture_entity_types.empty() ? EntityType::CapitalShip
                                                         : fixture_entity_types[i]};
            handles.push_back(owners.spawn(type, locations[i], rotation));
        }

        owners.refresh(queries);
    }

    tests::CollisionAgentStorage owners;
    SpatialQueryManager queries;
    std::vector<EntityId> handles{};
};

auto reference_trace_aabb(Vector3f const start,
                          Vector3f const end,
                          Vector3f const aabb_min,
                          Vector3f const aabb_max) -> float {
    constexpr auto no_hit{std::numeric_limits<float>::infinity()};
    auto const delta{end - start};
    float t_min{};
    float t_max{1.f};

    for (std::int32_t axis{}; axis < 3; ++axis) {
        auto const axis_delta{delta[axis]};
        if (axis_delta == 0.f) {
            if (start[axis] < aabb_min[axis] || start[axis] > aabb_max[axis]) {
                return no_hit;
            }
            continue;
        }

        auto t1{(aabb_min[axis] - start[axis]) / axis_delta};
        auto t2{(aabb_max[axis] - start[axis]) / axis_delta};
        if (t1 > t2) {
            std::swap(t1, t2);
        }

        t_min = std::max(t_min, t1);
        t_max = std::min(t_max, t2);
        if (t_min > t_max) {
            return no_hit;
        }
    }

    return t_min;
}

auto run_traces(TraceFixture const& fixture,
                std::span<Vector3f const> const starts,
                std::span<Vector3f const> const ends,
                std::optional<Vector3f> const moving_half_extent = std::nullopt) -> TraceHits {
    assert(starts.size() == ends.size());
    auto const count{static_cast<std::uint32_t>(starts.size())};
    Vectors3f trace_starts{count};
    Vectors3f trace_ends{count};
    trace_starts.reserve(count);
    trace_ends.reserve(count);
    trace_starts.unchecked_add_uninitialised(count);
    trace_ends.unchecked_add_uninitialised(count);

    auto const start_rows{vectors(trace_starts)};
    auto const end_rows{vectors(trace_ends)};
    for (std::uint32_t i{}; i < count; ++i) {
        start_rows.set(i, starts[i]);
        end_rows.set(i, ends[i]);
    }

    TraceHits hits{count};
    hits.reserve(count);
    hits.unchecked_add_uninitialised(count);
    auto const output{locations(hits)};
    std::span const hit_entities{hits.entities(), count};
    auto const from{vectors(std::as_const(trace_starts))};
    auto const to{vectors(std::as_const(trace_ends))};
    if (moving_half_extent) {
        fixture.queries.sweep_closest_aabbs(from, to, *moving_half_extent, output, hit_entities);
    } else {
        fixture.queries.trace_closest_lines(nullptr, from, to, output, hit_entities);
    }

    return hits;
}

struct ExpectedTrace {
    std::string name;
    Vector3f start;
    Vector3f end;
    std::int32_t expected_entity_index{-1};
    Vector3f expected_location{};
};

struct TraceGeometryCase {
    char const* name;
    std::vector<Vector3f> locations;
    Vector3f half_extents;
    std::vector<ExpectedTrace> traces;
    CellCoord grid_dimensions{trace_grid_dims};
    Vector3f cell_dimensions{trace_cell_dims};
};

class UniformGridTraceGeometry : public ::testing::TestWithParam<TraceGeometryCase> {};

auto axis_traces(float const start, float const end, float const contact)
    -> std::vector<ExpectedTrace> {
    std::vector<ExpectedTrace> cases;
    for (std::int32_t axis{}; axis < 3; ++axis) {
        for (auto const sign : {1.f, -1.f}) {
            ExpectedTrace trace{
                std::string{sign > 0.f ? "Positive " : "Negative "} + "XYZ" [axis], {}, {}, 0};
            trace.start[axis] = sign * start;
            trace.end[axis] = sign * end;
            trace.expected_location[axis] = sign * contact;
            cases.push_back(std::move(trace));
        }
    }

    return cases;
}

void check_traces(TraceFixture const& fixture, std::span<ExpectedTrace const> const cases) {
    std::vector<Vector3f> starts{};
    std::vector<Vector3f> ends{};
    starts.reserve(static_cast<std::int32_t>(cases.size()));
    ends.reserve(static_cast<std::int32_t>(cases.size()));

    for (auto const& trace_case : cases) {
        starts.push_back(trace_case.start);
        ends.push_back(trace_case.end);
    }

    auto const hits{run_traces(fixture, starts, ends)};
    auto const count{hits.size()};
    auto const entities{hits.entities()};
    auto const locations{sim::locations(hits)};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const& trace_case{cases[i]};
        SCOPED_TRACE(trace_case.name);
        if (trace_case.expected_entity_index == -1) {
            EXPECT_FALSE(entities[i].is_valid());
            continue;
        }

        ASSERT_EQ(fixture.handles[trace_case.expected_entity_index], entities[i]);
        EXPECT_LE(size(trace_case.expected_location - locations[i]), hit_location_tolerance);
    }
}
}

/* ------------------------------------------------------------------------------------------ */
// Trace scenarios
/* ------------------------------------------------------------------------------------------ */
TEST(WorldlessSpaceGameSimulation, CollisionUniformGridTraceAppliesAABBCentre) {
    // A quarter turn moves the offset centre into a different grid cell and swaps X/Y extents.
    auto rotated_bounds{tests::make_uniform_bounds({20.f, 5.f, 10.f})};
    rotated_bounds.set_centre(EntityType::CapitalShip, {150.f, 0.f, 0.f});
    TraceFixture rotated{std::array{Vector3f{}},
                         rotated_bounds,
                         trace_grid_dims,
                         trace_cell_dims,
                         {},
                         Rotator3f{0.f, 90.f, 0.f}};
    std::array<Vector3f, 2> const rotated_starts{{{{-50.f, 150.f, 0.f}}, {{100.f, 0.f, 0.f}}}};
    std::array<Vector3f, 2> const rotated_ends{{{{50.f, 150.f, 0.f}}, {{200.f, 0.f, 0.f}}}};
    auto const rotated_hits{run_traces(rotated, rotated_starts, rotated_ends)};
    ASSERT_EQ(rotated.handles.front(), rotated_hits.entities()[0])
        << "Trace finds rotated box in its new grid cell";
    EXPECT_FALSE(rotated_hits.entities()[1].is_valid()) << "Trace misses old unrotated box";
    EXPECT_LE(size(Vector3f{{-5.f, 150.f, 0.f}} - sim::locations(rotated_hits)[0]), 0.001f)
        << "Rotated box has swapped extents";
    auto const swept{run_traces(rotated, rotated_starts, rotated_ends, Vector3f{{2.f, 2.f, 2.f}})};
    ASSERT_EQ(rotated.handles.front(), swept.entities()[0]) << "Sweep hits the rotated box";
    EXPECT_LE(size(Vector3f{{-7.f, 150.f, 0.f}} - sim::locations(swept)[0]), 0.001f)
        << "Sweep expands rotated world bounds";

    rotated.owners.orient(rotated.handles.front(), {});
    rotated.owners.refresh(rotated.queries);
    auto const updated_hits{run_traces(rotated, rotated_starts, rotated_ends)};
    EXPECT_FALSE(updated_hits.entities()[0].is_valid())
        << "Owner rotation update removes old rotated bounds";
    EXPECT_EQ(rotated.handles.front(), updated_hits.entities()[1])
        << "Owner rotation update reaches grid queries";

    std::array<EntityType, 4> const entity_types{{
        EntityType::PlayerShip,
        EntityType::Turret,
        EntityType::CapitalShip,
        EntityType::Fighter,
    }};
    std::array<Vector3f, 4> const mixed_locations{{
        {{-300.f, 0.f, 0.f}},
        {{-150.f, 0.f, 0.f}},
        {{0.f, 0.f, 0.f}},
        {{150.f, 0.f, 0.f}},
    }};
    std::array<Vector3f, 4> const local_centres{{
        {{5.f, -20.f, 3.f}},
        {{-6.f, -10.f, -2.f}},
        {{0.f, 0.f, 0.f}},
        {{8.f, 10.f, -4.f}},
    }};
    std::array<Vector3f, 4> const half_extents{{
        {{4.f, 5.f, 6.f}},
        {{7.f, 8.f, 9.f}},
        {{10.f, 11.f, 12.f}},
        {{13.f, 14.f, 15.f}},
    }};
    EntityAABBs mixed_bounds;
    auto const entity_type_count{static_cast<std::uint32_t>(entity_types.size())};
    for (std::uint32_t i{}; i < entity_type_count; ++i) {
        mixed_bounds.set_centre(entity_types[i], local_centres[i]);
        mixed_bounds.set_half_extents(entity_types[i], half_extents[i]);
    }

    TraceFixture const mixed_fixture{
        mixed_locations, mixed_bounds, trace_grid_dims, trace_cell_dims, entity_types};

    std::vector<Vector3f> mixed_starts{};
    std::vector<Vector3f> mixed_ends{};
    mixed_starts.reserve(entity_type_count);
    mixed_ends.reserve(entity_type_count);
    for (std::uint32_t i{}; i < entity_type_count; ++i) {
        auto const world_centre{mixed_locations[i] + local_centres[i]};
        mixed_starts.push_back(world_centre - Vector3f{{0.f, 50.f, 0.f}});
        mixed_ends.push_back(world_centre + Vector3f{{0.f, 50.f, 0.f}});
    }

    auto const mixed_hits{run_traces(mixed_fixture, mixed_starts, mixed_ends)};
    auto const mixed_entities{mixed_hits.entities()};
    auto const contacts{sim::locations(mixed_hits)};
    for (std::uint32_t i{}; i < entity_type_count; ++i) {
        SCOPED_TRACE(::testing::Message() << "index " << i);
        ASSERT_EQ(mixed_fixture.handles[i], mixed_entities[i])
            << "Mixed entity-type trace resolves its entity";
        auto const world_centre{mixed_locations[i] + local_centres[i]};
        auto const expected_type_contact{world_centre - Vector3f{{0.f, half_extents[i].y(), 0.f}}};
        EXPECT_LE(size(expected_type_contact - contacts[i]), hit_location_tolerance)
            << "Mixed entity-type trace applies its AABB row";
    }
}

TEST_P(UniformGridTraceGeometry, ReturnsExpectedContacts) {
    auto const& scenario{GetParam()};
    TraceFixture const fixture{scenario.locations,
                               tests::make_uniform_bounds(scenario.half_extents),
                               scenario.grid_dimensions,
                               scenario.cell_dimensions};

    check_traces(fixture, scenario.traces);
}

auto axis_parallel_traces() -> std::vector<ExpectedTrace> {
    auto cases{axis_traces(-150.f, 150.f, -10.f)};
    cases.insert(
        cases.end(),
        {
            {"X-parallel trace outside Y slab", {-150, 11, 0}, {150, 11, 0}, -1},
            {"Y-parallel trace outside X slab", {11, -150, 0}, {11, 150, 0}, -1},
            {"Z-parallel trace outside X slab", {11, 0, -150}, {11, 0, 150}, -1},
            {"Near-parallel trace inside slab",
             {-150, 9, 0},
             {150, 9.f + .0001f, 0},
             0,
             {-10, 9.f + .0001f * (140.f / 300.f), 0}},
            {"Near-parallel trace outside slab", {-150, 11, 0}, {150, 11.f + .0001f, 0}, -1},
        });
    return cases;
}

auto surface_contacts() -> std::vector<ExpectedTrace> {
    auto cases{axis_traces(-20.f, -10.f, -10.f)};
    cases.insert(
        cases.end(),
        {
            {"Segment starts on face and points outward", {10, 0, 0}, {20, 0, 0}, 0, {10, 0, 0}},
            {"Segment starts on face and points inward", {-10, 0, 0}, {}, 0, {-10, 0, 0}},
            {"Segment lies on AABB face", {-20, 10, 0}, {20, 10, 0}, 0, {-10, 10, 0}},
            {"Segment lies on AABB edge", {-20, 10, 10}, {20, 10, 10}, 0, {-10, 10, 10}},
            {"Segment grazes AABB corner", {-20, 0, 0}, {0, 20, 20}, 0, {-10, 10, 10}},
            {"Parallel segment just outside face", {-20, 10.5f, 0}, {20, 10.5f, 0}, -1},
        });
    return cases;
}

INSTANTIATE_TEST_SUITE_P(
    Collision,
    UniformGridTraceGeometry,
    ::testing::ValuesIn([] {
        std::vector<Vector3f> const origin{{}};
        std::vector<Vector3f> const at_fifty{{50, 0, 0}};
        Vector3f const half_extents{10, 10, 10};
        return std::to_array<TraceGeometryCase>(
            {{"XCellPlane",
              {{-10, 0, 0}},
              half_extents,
              {{"Y trace on plane", {0, -150, 0}, {0, 150, 0}, 0, {0, -10, 0}},
               {"Ends at origin", {150, 0, 0}, {}, 0, {}},
               {"Starts at origin", {}, {-150, 0, 0}, 0, {}}}},
             {"YCellPlane",
              {{0, -10, 0}},
              half_extents,
              {{"X trace on plane", {-150, 0, 0}, {150, 0, 0}, 0, {-10, 0, 0}},
               {"Ends at origin", {0, 150, 0}, {}, 0, {}}}},
             {"ZCellPlane",
              {{0, 0, -10}},
              half_extents,
              {{"X trace on plane", {-150, 0, 0}, {150, 0, 0}, 0, {-10, 0, 0}},
               {"Ends at origin", {0, 0, 150}, {}, 0, {}}}},
             {"CellEdge",
              {{10, -10, 0}},
              half_extents,
              {{"Positive diagonal", {-150, -150, 0}, {150, 150, 0}, 0, {}},
               {"Negative diagonal", {150, 150, 0}, {-150, -150, 0}, 0, {}}}},
             {"CellCorner",
              {{10, -10, -10}},
              half_extents,
              {{"Three-axis diagonal", {-150, -150, -150}, {150, 150, 150}, 0, {}}}},
             {"StopsAtEndpoint",
              at_fifty,
              half_extents,
              {{"AABB beyond endpoint", {}, {20, 0, 0}, -1}}},
             {"NearestHit",
              {{60, 0, 0}, {20, 0, 0}},
              {5, 5, 5},
              {{"Nearest of two entities", {}, {90, 0, 0}, 1, {15, 0, 0}}}},
             {"AxisParallelAndOrigin", origin, half_extents, axis_parallel_traces()},
             {"SurfaceContacts", origin, half_extents, surface_contacts()},
             {"ShortSegments",
              {{}},
              {10, 10, 10},
              {
                  {"Short segment stops before face", {-20.f, 0.f, 0.f}, {-10.5f, 0.f, 0.f}, -1},
                  {"Short segment stops on face",
                   {-20.f, 0.f, 0.f},
                   {-10.f, 0.f, 0.f},
                   0,
                   {-10.f, 0.f, 0.f}},
                  {"Short segment crosses face",
                   {-10.25f, 0.f, 0.f},
                   {-9.75f, 0.f, 0.f},
                   0,
                   {-10.f, 0.f, 0.f}},
                  {"Segment remains entirely inside",
                   {-1.f, 2.f, 3.f},
                   {1.f, 2.f, 3.f},
                   0,
                   {-1.f, 2.f, 3.f}},
                  {"Segment points away from AABB", {-20.f, 0.f, 0.f}, {-21.f, 0.f, 0.f}, -1},
              }},
             {"CrossCellNearestHit",
              {{150, 0, 0}, {-150, 0, 0}},
              {10, 10, 10},
              {
                  {"Positive trace returns nearest entity in earlier cell",
                   {-300.f, 0.f, 0.f},
                   {300.f, 0.f, 0.f},
                   1,
                   {-160.f, 0.f, 0.f}},
                  {"Negative trace returns nearest entity in earlier cell",
                   {300.f, 0.f, 0.f},
                   {-300.f, 0.f, 0.f},
                   0,
                   {160.f, 0.f, 0.f}},
              }},
             {"ProductionScale",
              {{-999000, 0, 0}, {999000, 0, 0}},
              {1000, 1000, 1000},
              {
                  {"Trace starts on negative production grid boundary",
                   {-1000000.f, 0.f, 0.f},
                   {-990000.f, 0.f, 0.f},
                   0,
                   {-1000000.f, 0.f, 0.f}},
                  {"Trace ends on positive production grid boundary",
                   {990000.f, 0.f, 0.f},
                   {1000000.f, 0.f, 0.f},
                   1,
                   {998000.f, 0.f, 0.f}},
                  {"Trace follows negative production grid boundary",
                   {-1000000.f, -5000.f, 0.f},
                   {-1000000.f, 5000.f, 0.f},
                   0,
                   {-1000000.f, -1000.f, 0.f}},
                  {"Trace follows positive production grid boundary",
                   {1000000.f, -5000.f, 0.f},
                   {1000000.f, 5000.f, 0.f},
                   -1},
                  {"Outside trace only touches positive production grid boundary",
                   {1010000.f, 0.f, 0.f},
                   {1000000.f, 0.f, 0.f},
                   -1},
              },
              grid_dims,
              cell_dims}});
    }()),
    [](auto const& info) { return info.param.name; });

TEST(WorldlessSpaceGameSimulation, CollisionUniformGridRebuildLifecycle) {
    Vector3f const initial_location{{-150.f, 0.f, 0.f}};
    Vector3f const moved_location{{150.f, 0.f, 0.f}};
    Vector3f const aabb_half_extents{{10.f, 10.f, 10.f}};
    constexpr float trace_offset{25.f};
    Vector3f const trace_delta{trace_offset, 0.f, 0.f};

    std::array<Vector3f, 1> const initial_locations{{initial_location}};
    TraceFixture fixture{initial_locations, tests::make_uniform_bounds(aabb_half_extents)};

    std::array<ExpectedTrace, 1> const initial_cases{{
        {"Trace finds entity in its initial cell",
         initial_location - trace_delta,
         initial_location + trace_delta,
         0,
         {{initial_location.x() - aabb_half_extents.x(), 0.f, 0.f}}},
    }};
    check_traces(fixture, initial_cases);

    fixture.owners.set_location(fixture.handles.front(), moved_location);
    fixture.owners.refresh(fixture.queries);
    std::array<ExpectedTrace, 2> const moved_cases{{
        {"Moved entity is removed from old cells",
         initial_location - trace_delta,
         initial_location + trace_delta,
         -1},
        {"Moved entity is added to new cells",
         moved_location - trace_delta,
         moved_location + trace_delta,
         0,
         {{moved_location.x() - aabb_half_extents.x(), 0.f, 0.f}}},
    }};
    check_traces(fixture, moved_cases);
}

TEST(WorldlessSpaceGameSimulation, CollisionUniformGridFilteredRebuildPreservesOrder) {
    std::array<Vector3f, 4> const locations{{{}, {}, {0.f, 250.f, 0.f}, {}}};
    TraceFixture fixture{locations, tests::make_uniform_bounds({60.f, 60.f, 60.f})};
    auto const& ids{fixture.handles};
    auto& healths{fixture.owners.entity_tables.healths()};
    healths[ids[0]] = Health{0};
    fixture.owners.refresh(fixture.queries);

    auto const& bounds{fixture.queries.entity_collision_bounds()};
    std::span const survivors{bounds.entity_ids(), bounds.size()};
    ASSERT_EQ(survivors.size(), 3u);
    EXPECT_EQ(survivors[0], ids[1]);
    EXPECT_EQ(survivors[1], ids[2]);
    EXPECT_EQ(survivors[2], ids[3]);

    FrameArray<OverlapEntryCount> counts{std::pmr::get_default_resource()};
    fixture.queries.detect_overlaps(counts);
    ASSERT_EQ(counts.num(), 3u);
    EXPECT_EQ(counts[0], 1u);
    EXPECT_EQ(counts[1], 0u);
    EXPECT_EQ(counts[2], 1u);

    std::array const starts{Vector3f{-150.f, 0.f, 0.f}};
    std::array const ends{Vector3f{150.f, 0.f, 0.f}};
    auto const tied{run_traces(fixture, starts, ends)};
    EXPECT_EQ(tied.entities()[0], ids[1]);

    for (auto const id : survivors) {
        healths[id] = Health{0};
    }

    fixture.owners.refresh(fixture.queries);
    EXPECT_EQ(fixture.queries.entity_collision_bounds().size(), 0u);
    fixture.queries.detect_overlaps(counts);
    EXPECT_TRUE(counts.is_empty());
    auto const empty{run_traces(fixture, starts, ends)};
    EXPECT_FALSE(empty.entities()[0].is_valid());
}

TEST(WorldlessSpaceGameSimulation, CollisionUniformGridTraceDeterministicReferenceSweep) {
    std::array<std::uint32_t, 3> const seeds{0x51A8B3, 0x19C0DE, 0x7A11CE};
    constexpr std::int32_t entity_count{32};
    constexpr std::int32_t trace_count{512};
    constexpr float entity_extent{320.f};
    constexpr float trace_extent{800.f};
    Vector3f const targeted_trace_extent{{64.f, 64.f, 64.f}};
    Vector3f const local_aabb_centre{{3.f, -5.f, 7.f}};
    Vector3f const aabb_half_extents{{7.f, 11.f, 13.f}};

    for (auto const seed : seeds) {
        SCOPED_TRACE(::testing::Message() << "seed " << seed);
        std::mt19937 engine{seed};
        auto const random_point{[&engine](float extent) -> Vector3f {
            std::uniform_real_distribution<float> coordinate{-extent, extent};
            return {coordinate(engine), coordinate(engine), coordinate(engine)};
        }};

        std::vector<Vector3f> entity_locations{};
        entity_locations.reserve(entity_count);
        for (std::int32_t i{}; i < entity_count; ++i) {
            entity_locations.push_back(random_point(entity_extent));
        }

        std::vector<ExpectedTrace> traces(trace_count);
        for (std::int32_t i{}; i < trace_count; ++i) {
            auto& trace{traces[i]};
            trace.name = std::to_string(i);
            if (i < entity_count) {
                auto const centre{entity_locations[i] + local_aabb_centre};
                auto const offset{i % 2 == 0 ? -targeted_trace_extent : targeted_trace_extent};
                trace.start = centre + offset;
                trace.end = centre - offset;
            } else {
                trace.start = random_point(trace_extent);
                trace.end = random_point(trace_extent);
                if (!is_position_in_bounds({400.f, 400.f, 400.f}, trace.start)) {
                    continue;
                }
            }

            auto nearest_t{std::numeric_limits<float>::infinity()};
            for (std::int32_t i_entity{}; i_entity < entity_count; ++i_entity) {
                auto const world_centre{entity_locations[i_entity] + local_aabb_centre};
                auto const hit_t{reference_trace_aabb(trace.start,
                                                      trace.end,
                                                      world_centre - aabb_half_extents,
                                                      world_centre + aabb_half_extents)};
                if (hit_t < nearest_t) {
                    nearest_t = hit_t;
                    trace.expected_entity_index = i_entity;
                }
            }

            if (trace.expected_entity_index != -1) {
                trace.expected_location = trace.start + (trace.end - trace.start) * nearest_t;
            }
        }

        auto bounds{tests::make_uniform_bounds(aabb_half_extents)};
        bounds.set_centre(EntityType::CapitalShip, local_aabb_centre);
        TraceFixture const fixture{entity_locations, bounds};
        check_traces(fixture, traces);
    }
}

TEST(WorldlessSpaceGameSimulation, CollisionUniformGridWideAABB) {
    Vector3f const wide_half_extents{{160.f, 160.f, 160.f}};
    std::array<Vector3f, 1> const wide_locations{{Vector3f{}}};
    TraceFixture const wide_fixture{wide_locations, tests::make_uniform_bounds(wide_half_extents)};

    std::array<ExpectedTrace, 1> const wide_cases{{
        {"Diagonal trace resolves three-axis multi-cell AABB",
         {{-300.f, -300.f, -300.f}},
         {{300.f, 300.f, 300.f}},
         0,
         {{-160.f, -160.f, -160.f}}},
    }};
    check_traces(wide_fixture, wide_cases);
}

TEST(WorldlessSpaceGameSimulation, CollisionUniformGridSweepSkipsFighter) {
    std::array<Vector3f, 2> const locations{{{-100.f, 0.f, 0.f}, {100.f, 0.f, 0.f}}};
    std::array const types{EntityType::Fighter, EntityType::CapitalShip};
    TraceFixture fixture{locations,
                         tests::make_uniform_bounds({10.f, 10.f, 10.f}),
                         trace_grid_dims,
                         trace_cell_dims,
                         types};

    std::array const starts{Vector3f{-200.f, 0.f, 0.f}};
    std::array const ends{Vector3f{200.f, 0.f, 0.f}};
    auto const hits{run_traces(fixture, starts, ends, Vector3f{20.f, 20.f, 20.f})};
    ASSERT_EQ(fixture.handles[1], hits.entities()[0]);
    EXPECT_LE(size(Vector3f{70.f, 0.f, 0.f} - sim::locations(hits)[0]), hit_location_tolerance);
}

}
