#include "../support/collision_agent_storage.h"
#include <ioj/column_math.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/collision/line_traces.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/collision/world_aabbs.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ioj::sim {
namespace {
collision::CellCoord const grid_dims{400, 400, 5};
Vector3f const cell_dims{{5000.f, 5000.f, 20000.f}};
collision::CellCoord const trace_grid_dims{8, 8, 8};
Vector3f const trace_cell_dims{{100.f, 100.f, 100.f}};
constexpr float hit_location_tolerance{0.001f};

struct TraceFixture {
    TraceFixture(std::span<Vector3f const> const locations,
                 collision::EntityAABBs const& bounds,
                 collision::CellCoord const fixture_grid_dims = trace_grid_dims,
                 Vector3f const fixture_cell_dims = trace_cell_dims,
                 std::span<EntityType const> const fixture_entity_types = {},
                 Rotator3f const rotation = Rotator3f{})
        : queries{collision::ValidCollisionGridSpec::make({fixture_grid_dims, fixture_cell_dims}),
                  bounds} {
        auto const count{static_cast<std::int32_t>(locations.size())};
        assert(fixture_entity_types.empty() ||
               static_cast<std::int32_t>(fixture_entity_types.size()) == count);
        handles.reserve(static_cast<std::size_t>(count));
        for (std::int32_t i{}; i < count; ++i) {
            auto const type{fixture_entity_types.empty() ? EntityType::CapitalShip
                                                         : fixture_entity_types[i]};
            handles.push_back(owners.spawn(type, locations[i], rotation, 1, Team::Blue));
        }

        owners.publish();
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

auto make_line_traces(std::span<Vector3f const> const starts, std::span<Vector3f const> const ends)
    -> LineTraces {
    assert(static_cast<std::int32_t>(starts.size()) == static_cast<std::int32_t>(ends.size()));

    LineTraces traces;
    auto const count{static_cast<std::int32_t>(starts.size())};
    traces.set_num(count);
    auto const columns{traces.view()};
    auto const trace_starts{columns.starts().resolve()};
    auto const trace_ends{columns.ends().resolve()};
    for (std::int32_t i{}; i < count; ++i) {
        set_vector(trace_starts, i, starts[i]);
        set_vector(trace_ends, i, ends[i]);
    }

    return traces;
}

auto run_traces(TraceFixture const& fixture,
                std::span<Vector3f const> const starts,
                std::span<Vector3f const> const ends) -> TraceHits {
    auto const traces{make_line_traces(starts, ends)};

    TraceHits hits;
    hits.add_defaulted(traces.num());
    auto const view{traces.const_view()};
    fixture.queries.trace_closest_lines(
        nullptr, {}, view.starts().resolve(), view.ends().resolve(), hits.view());

    return hits;
}

auto run_sweeps(TraceFixture const& fixture,
                std::span<Vector3f const> const starts,
                std::span<Vector3f const> const ends,
                Vector3f const moving_half_extent,
                collision::TraceEntityFilter const entity_filter =
                    collision::TraceEntityFilter::None) -> TraceHits {
    auto const traces{make_line_traces(starts, ends)};

    TraceHits hits;
    hits.add_defaulted(traces.num());
    auto const view{traces.const_view()};
    fixture.queries.sweep_closest_aabbs(view.starts().resolve(),
                                        view.ends().resolve(),
                                        moving_half_extent,
                                        hits.view(),
                                        entity_filter);
    return hits;
}

struct ExpectedTrace {
    std::string name;
    Vector3f start;
    Vector3f end;
    TraceHit::value_type expected_hit;
    Vector3f expected_location{};
    std::int32_t expected_entity_index{};
};

struct TraceGeometryCase {
    char const* name;
    std::vector<Vector3f> locations;
    Vector3f half_extents;
    std::vector<ExpectedTrace> traces;
    collision::CellCoord grid_dimensions{trace_grid_dims};
    Vector3f cell_dimensions{trace_cell_dims};
};

class UniformGridTraceGeometry : public ::testing::TestWithParam<TraceGeometryCase> {};

auto axis_traces(float const start, float const end, float const contact)
    -> std::vector<ExpectedTrace> {
    std::vector<ExpectedTrace> cases;
    for (std::int32_t axis{}; axis < 3; ++axis) {
        for (auto const sign : {1.f, -1.f}) {
            ExpectedTrace trace{
                std::string{sign > 0.f ? "Positive " : "Negative "} + "XYZ" [axis], {}, {}, 1};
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
    auto const count{static_cast<std::int32_t>(cases.size())};
    auto const view{hits.const_view().resolve()};
    auto const hit_flags{view.hits()};
    auto const entities{view.entities()};
    auto const locations{view.locations()};
    for (std::int32_t i{}; i < count; ++i) {
        auto const& trace_case{cases[i]};
        SCOPED_TRACE(trace_case.name);
        EXPECT_EQ(trace_case.expected_hit, hit_flags[i].value());
        if (trace_case.expected_hit == 0 || hit_flags[i].value() == 0) {
            continue;
        }

        EXPECT_EQ(fixture.handles[trace_case.expected_entity_index], entities[i]);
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
    EXPECT_EQ(TraceHit{1}, rotated_hits.const_view().hits()[0])
        << "Trace finds rotated box in its new grid cell";
    EXPECT_EQ(TraceHit{0}, rotated_hits.const_view().hits()[1]) << "Trace misses old unrotated box";
    EXPECT_LE(size(Vector3f{{-5.f, 150.f, 0.f}} - rotated_hits.const_view().locations()[0]), 0.001f)
        << "Rotated box has swapped extents";
    auto const swept{run_sweeps(rotated, rotated_starts, rotated_ends, Vector3f{{2.f, 2.f, 2.f}})};
    EXPECT_EQ(TraceHit{1}, swept.const_view().hits()[0]) << "Sweep hits the rotated box";
    EXPECT_LE(size(Vector3f{{-7.f, 150.f, 0.f}} - swept.const_view().locations()[0]), 0.001f)
        << "Sweep expands rotated world bounds";

    rotated.owners.orient(rotated.handles.front(), {});
    rotated.owners.refresh(rotated.queries);
    auto const updated_hits{run_traces(rotated, rotated_starts, rotated_ends)};
    EXPECT_EQ(TraceHit{0}, updated_hits.const_view().hits()[0])
        << "Owner rotation update removes old rotated bounds";
    EXPECT_EQ(TraceHit{1}, updated_hits.const_view().hits()[1])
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
    collision::EntityAABBs mixed_bounds;
    auto const entity_type_count{static_cast<std::int32_t>(entity_types.size())};
    for (std::int32_t i{}; i < entity_type_count; ++i) {
        mixed_bounds.set_centre(entity_types[i], local_centres[i]);
        mixed_bounds.set_half_extents(entity_types[i], half_extents[i]);
    }

    TraceFixture const mixed_fixture{
        mixed_locations, mixed_bounds, trace_grid_dims, trace_cell_dims, entity_types};

    std::vector<Vector3f> mixed_starts{};
    std::vector<Vector3f> mixed_ends{};
    mixed_starts.reserve(entity_type_count);
    mixed_ends.reserve(entity_type_count);
    for (std::int32_t i{}; i < entity_type_count; ++i) {
        auto const world_centre{mixed_locations[i] + local_centres[i]};
        mixed_starts.push_back(world_centre - Vector3f{{0.f, 50.f, 0.f}});
        mixed_ends.push_back(world_centre + Vector3f{{0.f, 50.f, 0.f}});
    }

    auto const mixed_hits{run_traces(mixed_fixture, mixed_starts, mixed_ends)};
    auto const mixed_hit_flags{mixed_hits.const_view().hits()};
    for (std::int32_t i{}; i < entity_type_count; ++i) {
        SCOPED_TRACE(::testing::Message() << "index " << i);
        EXPECT_EQ(TraceHit{1}, mixed_hit_flags[i]) << "Mixed entity-type trace records a hit";
        if (mixed_hit_flags[i].value() == 0) {
            continue;
        }

        EXPECT_EQ(mixed_fixture.handles[i], mixed_hits.const_view().entities()[i])
            << "Mixed entity-type trace resolves its entity";
        auto const world_centre{mixed_locations[i] + local_centres[i]};
        auto const expected_type_contact{world_centre - Vector3f{{0.f, half_extents[i].y(), 0.f}}};
        EXPECT_LE(size(expected_type_contact - mixed_hits.const_view().locations()[i]),
                  hit_location_tolerance)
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
            {"X-parallel trace outside Y slab", {-150, 11, 0}, {150, 11, 0}, 0},
            {"Y-parallel trace outside X slab", {11, -150, 0}, {11, 150, 0}, 0},
            {"Z-parallel trace outside X slab", {11, 0, -150}, {11, 0, 150}, 0},
            {"Near-parallel trace inside slab",
             {-150, 9, 0},
             {150, 9.f + .0001f, 0},
             1,
             {-10, 9.f + .0001f * (140.f / 300.f), 0}},
            {"Near-parallel trace outside slab", {-150, 11, 0}, {150, 11.f + .0001f, 0}, 0},
        });
    return cases;
}

auto surface_contacts() -> std::vector<ExpectedTrace> {
    auto cases{axis_traces(-20.f, -10.f, -10.f)};
    cases.insert(
        cases.end(),
        {
            {"Segment starts on face and points outward", {10, 0, 0}, {20, 0, 0}, 1, {10, 0, 0}},
            {"Segment starts on face and points inward", {-10, 0, 0}, {}, 1, {-10, 0, 0}},
            {"Segment lies on AABB face", {-20, 10, 0}, {20, 10, 0}, 1, {-10, 10, 0}},
            {"Segment lies on AABB edge", {-20, 10, 10}, {20, 10, 10}, 1, {-10, 10, 10}},
            {"Segment grazes AABB corner", {-20, 0, 0}, {0, 20, 20}, 1, {-10, 10, 10}},
            {"Parallel segment just outside face", {-20, 10.5f, 0}, {20, 10.5f, 0}, 0},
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
              {{"Y trace on plane", {0, -150, 0}, {0, 150, 0}, 1, {0, -10, 0}},
               {"Ends at origin", {150, 0, 0}, {}, 1, {}},
               {"Starts at origin", {}, {-150, 0, 0}, 1, {}}}},
             {"YCellPlane",
              {{0, -10, 0}},
              half_extents,
              {{"X trace on plane", {-150, 0, 0}, {150, 0, 0}, 1, {-10, 0, 0}},
               {"Ends at origin", {0, 150, 0}, {}, 1, {}}}},
             {"ZCellPlane",
              {{0, 0, -10}},
              half_extents,
              {{"X trace on plane", {-150, 0, 0}, {150, 0, 0}, 1, {-10, 0, 0}},
               {"Ends at origin", {0, 0, 150}, {}, 1, {}}}},
             {"CellEdge",
              {{10, -10, 0}},
              half_extents,
              {{"Positive diagonal", {-150, -150, 0}, {150, 150, 0}, 1, {}},
               {"Negative diagonal", {150, 150, 0}, {-150, -150, 0}, 1, {}}}},
             {"CellCorner",
              {{10, -10, -10}},
              half_extents,
              {{"Three-axis diagonal", {-150, -150, -150}, {150, 150, 150}, 1, {}}}},
             {"StopsAtEndpoint",
              at_fifty,
              half_extents,
              {{"AABB beyond endpoint", {}, {20, 0, 0}, 0}}},
             {"NearestHit",
              {{60, 0, 0}, {20, 0, 0}},
              {5, 5, 5},
              {{"Nearest of two entities", {}, {90, 0, 0}, 1, {15, 0, 0}, 1}}},
             {"AxisParallelAndOrigin", origin, half_extents, axis_parallel_traces()},
             {"SurfaceContacts", origin, half_extents, surface_contacts()},
             {"ShortSegments",
              {{}},
              {10, 10, 10},
              {
                  {"Short segment stops before face", {-20.f, 0.f, 0.f}, {-10.5f, 0.f, 0.f}, 0},
                  {"Short segment stops on face",
                   {-20.f, 0.f, 0.f},
                   {-10.f, 0.f, 0.f},
                   1,
                   {-10.f, 0.f, 0.f}},
                  {"Short segment crosses face",
                   {-10.25f, 0.f, 0.f},
                   {-9.75f, 0.f, 0.f},
                   1,
                   {-10.f, 0.f, 0.f}},
                  {"Segment remains entirely inside",
                   {-1.f, 2.f, 3.f},
                   {1.f, 2.f, 3.f},
                   1,
                   {-1.f, 2.f, 3.f}},
                  {"Segment points away from AABB", {-20.f, 0.f, 0.f}, {-21.f, 0.f, 0.f}, 0},
              }},
             {"CrossCellNearestHit",
              {{150, 0, 0}, {-150, 0, 0}},
              {10, 10, 10},
              {
                  {"Positive trace returns nearest entity in earlier cell",
                   {-300.f, 0.f, 0.f},
                   {300.f, 0.f, 0.f},
                   1,
                   {-160.f, 0.f, 0.f},
                   1},
                  {"Negative trace returns nearest entity in earlier cell",
                   {300.f, 0.f, 0.f},
                   {-300.f, 0.f, 0.f},
                   1,
                   {160.f, 0.f, 0.f},
                   0},
              }},
             {"ProductionScale",
              {{-999000, 0, 0}, {999000, 0, 0}},
              {1000, 1000, 1000},
              {
                  {"Trace starts on negative production grid boundary",
                   {-1000000.f, 0.f, 0.f},
                   {-990000.f, 0.f, 0.f},
                   1,
                   {-1000000.f, 0.f, 0.f},
                   0},
                  {"Trace ends on positive production grid boundary",
                   {990000.f, 0.f, 0.f},
                   {1000000.f, 0.f, 0.f},
                   1,
                   {998000.f, 0.f, 0.f},
                   1},
                  {"Trace follows negative production grid boundary",
                   {-1000000.f, -5000.f, 0.f},
                   {-1000000.f, 5000.f, 0.f},
                   1,
                   {-1000000.f, -1000.f, 0.f},
                   0},
                  {"Trace follows positive production grid boundary",
                   {1000000.f, -5000.f, 0.f},
                   {1000000.f, 5000.f, 0.f},
                   0},
                  {"Outside trace only touches positive production grid boundary",
                   {1010000.f, 0.f, 0.f},
                   {1000000.f, 0.f, 0.f},
                   0},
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
         1,
         {{initial_location.x() - aabb_half_extents.x(), 0.f, 0.f}}},
    }};
    check_traces(fixture, initial_cases);

    fixture.owners.set_location(fixture.handles.front(), moved_location);
    fixture.owners.refresh(fixture.queries);
    std::array<ExpectedTrace, 2> const moved_cases{{
        {"Moved entity is removed from old cells",
         initial_location - trace_delta,
         initial_location + trace_delta,
         0},
        {"Moved entity is added to new cells",
         moved_location - trace_delta,
         moved_location + trace_delta,
         1,
         {{moved_location.x() - aabb_half_extents.x(), 0.f, 0.f}}},
    }};
    check_traces(fixture, moved_cases);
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
                if (!collision::is_position_in_bounds({400.f, 400.f, 400.f}, trace.start)) {
                    trace.expected_hit = 0;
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

            trace.expected_hit = std::isfinite(nearest_t);
            if (trace.expected_hit != 0) {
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
         1,
         {{-160.f, -160.f, -160.f}}},
    }};
    check_traces(wide_fixture, wide_cases);
}

TEST(WorldlessSpaceGameSimulation, CollisionUniformGridStaticGeometry) {
    Vector3f const dynamic_location{{100.f, 0.f, 0.f}};
    Vector3f const half_extents{{10.f, 10.f, 10.f}};
    std::array<Vector3f, 1> const dynamic_locations{{dynamic_location}};
    TraceFixture fixture{dynamic_locations, tests::make_uniform_bounds(half_extents)};

    auto set_static_aabb{[&fixture](Vector3f const min_point, Vector3f const max_point) {
        collision::WorldAABBs static_aabbs;
        static_aabbs.add(min_point, max_point);
        fixture.queries.set_static_collision(std::move(static_aabbs));
    }};
    std::array<Vector3f, 1> const starts{{{{-200.f, 0.f, 0.f}}}};
    std::array<Vector3f, 1> const ends{{{{200.f, 0.f, 0.f}}}};

    set_static_aabb({{-60.f, -10.f, -10.f}}, {{-40.f, 10.f, 10.f}});
    auto static_hits{run_traces(fixture, starts, ends)};
    EXPECT_EQ(TraceHit{1}, static_hits.const_view().hits()[0]) << "Static AABB is traceable";
    EXPECT_TRUE(!static_hits.const_view().entities()[0].is_valid())
        << "Static hit has no dynamic entity";
    EXPECT_LE(size(Vector3f{{-60.f, 0.f, 0.f}} - static_hits.const_view().locations()[0]),
              hit_location_tolerance)
        << "Static hit reports nearest entry point";

    set_static_aabb({{-60.f, 100.f, -10.f}}, {{-40.f, 120.f, 10.f}});
    std::array<Vector3f, 1> const offset_starts{{{{-200.f, 80.f, 0.f}}}};
    std::array<Vector3f, 1> const offset_ends{{{{200.f, 80.f, 0.f}}}};
    auto const offset_hits{run_traces(fixture, offset_starts, offset_ends)};
    EXPECT_EQ(TraceHit{0}, offset_hits.const_view().hits()[0])
        << "Offset line misses static geometry";
    auto const sweep_hits{
        run_sweeps(fixture, offset_starts, offset_ends, Vector3f{{20.f, 20.f, 20.f}})};
    EXPECT_EQ(TraceHit{1}, sweep_hits.const_view().hits()[0])
        << "AABB sweep detects static geometry";
    EXPECT_LE(size(Vector3f{{-80.f, 80.f, 0.f}} - sweep_hits.const_view().locations()[0]),
              hit_location_tolerance)
        << "AABB sweep reports expanded entry point";

    std::array<Vector3f, 1> const fighter_locations{{{{-100.f, 0.f, 0.f}}}};
    std::array<EntityType, 1> const fighter_types{{EntityType::Fighter}};
    TraceFixture fighter_fixture{fighter_locations,
                                 tests::make_uniform_bounds(half_extents),
                                 trace_grid_dims,
                                 trace_cell_dims,
                                 fighter_types};
    collision::WorldAABBs blocked_static_aabbs;
    blocked_static_aabbs.add({{50.f, -10.f, -10.f}}, {{70.f, 10.f, 10.f}});
    fighter_fixture.queries.set_static_collision(std::move(blocked_static_aabbs));

    auto const fighter_masked_hits{
        run_sweeps(fighter_fixture, starts, ends, Vector3f{{20.f, 20.f, 20.f}})};
    EXPECT_EQ(fighter_fixture.handles[0], fighter_masked_hits.const_view().entities()[0])
        << "Fighter is the closest sweep hit before static geometry";
    auto const static_geometry_hits{run_sweeps(fighter_fixture,
                                               starts,
                                               ends,
                                               Vector3f{{20.f, 20.f, 20.f}},
                                               collision::TraceEntityFilter::ExcludeFighters)};
    EXPECT_EQ(TraceHit{1}, static_geometry_hits.const_view().hits()[0])
        << "Static geometry remains after fighter exclusion";
    EXPECT_TRUE(!static_geometry_hits.const_view().entities()[0].is_valid())
        << "Fighter exclusion returns the static obstacle";

    set_static_aabb({{-60.f, -10.f, -10.f}}, {{-40.f, 10.f, 10.f}});
    fixture.owners.refresh(fixture.queries);
    auto const rebuilt_static_hits{run_traces(fixture, starts, ends)};
    EXPECT_EQ(TraceHit{1}, rebuilt_static_hits.const_view().hits()[0]);
    EXPECT_FALSE(rebuilt_static_hits.const_view().entities()[0].is_valid())
        << "Static geometry survives dynamic rebuild";

    set_static_aabb({{140.f, -10.f, -10.f}}, {{160.f, 10.f, 10.f}});
    auto const dynamic_hits{run_traces(fixture, starts, ends)};
    EXPECT_EQ(fixture.handles[0], dynamic_hits.const_view().entities()[0])
        << "Closer dynamic geometry wins over static geometry";
}

}
