#include "support/collision_agent_storage.h"
#include "support/simulation_test_support.h"
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/spatial_query_manager.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <memory_resource>
#include <vector>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif

namespace ioj::sim::tests {

namespace {
constexpr std::size_t overlap_frame_memory_capacity{4 * 1024 * 1024};

struct EntityMove {
    EntityId id;
    Vector3f location;
    Rotator3f rotation{};
};

struct OverlapFixture {
    explicit OverlapFixture(Vector3f const capital_half_extents = {{10.f, 10.f, 10.f}},
                            Vector3f const capital_centre = Vector3f{},
                            Vector3f const turret_half_extents = {{10.f, 10.f, 10.f}})
        : query_manager{collision::ValidCollisionGridSpec{{{40, 40, 40}, {50.f, 50.f, 50.f}}}, [&] {
                            auto bounds{make_uniform_bounds({10.f, 10.f, 10.f})};
                            bounds.set_centre(EntityType::CapitalShip, capital_centre);
                            bounds.set_half_extents(EntityType::CapitalShip, capital_half_extents);
                            bounds.set_half_extents(EntityType::Turret, turret_half_extents);
                            return bounds;
                        }()} {}

    void refresh_and_detect_overlaps(std::span<EntityId const> const overlap_candidates) {
        owners.refresh(query_manager);
        FrameScratchScope scratch_scope{frame_memory};
        query_manager.detect_overlaps(owners.entity_tables,
                                      overlap_candidates,
                                      entity_overlaps,
                                      static_overlaps,
                                      &frame_memory);
    }

    auto spawn(Vector3f const location,
               EntityType const type = EntityType::CapitalShip,
               Rotator3f const rotation = Rotator3f{}) -> EntityId {
        return owners.spawn(type, location, rotation);
    }

    void finish_spawning() {
        query_manager.set_static_collision(std::move(static_bounds));
        owners.publish();
        owners.refresh(query_manager);
    }

    void run_tick(std::initializer_list<EntityMove> const moves) {
        std::vector<EntityId> candidates;
        candidates.reserve(moves.size());
        for (auto const& move : moves) {
            owners.set_location(move.id, move.location);
            owners.orient(move.id, move.rotation);
            candidates.push_back(move.id);
        }
        owners.publish();
        refresh_and_detect_overlaps(candidates);
    }

    void run_quiet_tick() {
        owners.publish();
        refresh_and_detect_overlaps({});
    }

    collision::EntityEntityOverlaps entity_overlaps;
    FrameArray<EntityId> static_overlaps{std::pmr::get_default_resource()};
    collision::WorldAABBs static_bounds;
    CollisionAgentStorage owners;
    FrameMemoryResource frame_memory{overlap_frame_memory_capacity};
    SpatialQueryManager query_manager;
};

void check_single_pair(collision::EntityEntityOverlaps::CompactConstView const overlaps,
                       EntityId const lhs,
                       EntityId const rhs) {
    ASSERT_EQ(overlaps.num(), 1);
    auto const first{overlaps.first_entities()[0]};
    auto const second{overlaps.second_entities()[0]};
    EXPECT_TRUE((first == lhs && second == rhs) || (first == rhs && second == lhs));
}

}

TEST(EntityAABBOverlaps, FighterContactsTheWholeWorldBoxOfARotatedCapital) {
    OverlapFixture fixture{Vector3f{100.f, 10.f, 10.f}};
    Rotator3f const rotation{0.f, 50.f, 0.f};
    auto const capital{fixture.spawn({}, EntityType::CapitalShip, rotation)};
    auto const fighter{fixture.spawn({-35.f, 35.f, 0.f}, EntityType::Fighter)};
    fixture.finish_spawning();
    fixture.run_tick({{fighter, {-35.f, 35.f, 0.f}}});
    check_single_pair(fixture.entity_overlaps.const_view(), fighter, capital);
    fixture.run_tick({{fighter, {-350.f, 350.f, 0.f}}});
    EXPECT_EQ(fixture.entity_overlaps.num(), 0);
}

TEST(EntityAABBOverlaps, MovedEntityOverlapsStationaryEntity) {
    OverlapFixture fixture;
    auto const stationary{fixture.spawn({})};
    auto const moved{fixture.spawn({{100.f, 0.f, 0.f}})};
    fixture.finish_spawning();

    fixture.run_tick({{moved, {15.f, 0.f, 0.f}}});

    check_single_pair(fixture.entity_overlaps.const_view(), moved, stationary);
    EXPECT_EQ(fixture.static_overlaps.num(), 0)
        << "A dynamic-only overlap produces no static record";
}

TEST(EntityAABBOverlaps, TwoMovedEntitiesProduceOnePair) {
    OverlapFixture fixture;
    auto const first{fixture.spawn({{-100.f, 0.f, 0.f}})};
    auto const second{fixture.spawn({{100.f, 0.f, 0.f}})};
    fixture.finish_spawning();

    fixture.run_tick({{first, {-5.f, 0.f, 0.f}}, {second, {5.f, 0.f, 0.f}}});

    check_single_pair(fixture.entity_overlaps.const_view(), first, second);
}

TEST(EntityAABBOverlaps, SharedCellWithoutExactOverlapProducesNoPair) {
    OverlapFixture fixture{{{5.f, 5.f, 5.f}}};
    fixture.spawn({{40.f, 10.f, 10.f}});
    auto const moved{fixture.spawn({{20.f, 10.f, 10.f}})};
    fixture.finish_spawning();

    fixture.run_tick({{moved, {10.f, 10.f, 10.f}}});

    EXPECT_EQ(fixture.entity_overlaps.num(), 0)
        << "Broad-phase cell sharing is rejected by exact AABB testing";
}

TEST(EntityAABBOverlaps, MultiCellOverlapProducesOnePair) {
    OverlapFixture fixture{{{120.f, 120.f, 120.f}}};
    auto const stationary{fixture.spawn({{0.f, 0.f, 0.f}})};
    auto const moved{fixture.spawn({{400.f, 0.f, 0.f}})};
    fixture.finish_spawning();

    fixture.run_tick({{moved, {10.f, 0.f, 0.f}}});

    check_single_pair(fixture.entity_overlaps.const_view(), moved, stationary);
}

TEST(EntityAABBOverlaps, SelfAndQuietTicksProduceNoPairs) {
    OverlapFixture fixture;
    auto const entity{fixture.spawn({{0.f, 0.f, 0.f}})};
    fixture.finish_spawning();

    fixture.run_tick({{entity, {1.f, 0.f, 0.f}}});
    EXPECT_EQ(fixture.entity_overlaps.num(), 0) << "Moved entity is never paired with itself";

    fixture.run_quiet_tick();
    EXPECT_EQ(fixture.entity_overlaps.num(), 0) << "A quiet tick publishes an empty overlap result";
}

struct StaticOverlapCase {
    char const* name;
    float half_extent;
    Vector3f minimum;
    Vector3f maximum;
    Vector3f start;
    Vector3f end;
    bool overlaps{true};
};

class StaticEntityAABBOverlaps : public ::testing::TestWithParam<StaticOverlapCase> {};

TEST_P(StaticEntityAABBOverlaps, ReportsExactOverlapOnce) {
    auto const& test{GetParam()};
    OverlapFixture fixture{{{test.half_extent, test.half_extent, test.half_extent}}};
    fixture.static_bounds.add(test.minimum, test.maximum);
    auto const moved{fixture.spawn(test.start)};
    fixture.finish_spawning();
    fixture.run_tick({{moved, test.end}});

    if (test.overlaps) {
        ASSERT_EQ(fixture.static_overlaps.num(), 1u);
        EXPECT_EQ(fixture.static_overlaps[0], moved);
    } else {
        EXPECT_EQ(fixture.static_overlaps.num(), 0);
    }
    EXPECT_EQ(fixture.entity_overlaps.num(), 0) << "A static-only overlap produces no dynamic pair";
}

INSTANTIATE_TEST_SUITE_P(
    Geometry,
    StaticEntityAABBOverlaps,
    ::testing::Values(StaticOverlapCase{"MovedEntityOverlapsOneStaticAABB",
                                        10.f,
                                        {-10.f, -10.f, -10.f},
                                        {10.f, 10.f, 10.f},
                                        {100.f, 0.f, 0.f},
                                        {15.f, 0.f, 0.f}},
                      StaticOverlapCase{"SharedCellWithoutExactStaticOverlapProducesNoRecord",
                                        5.f,
                                        {30.f, 5.f, 5.f},
                                        {40.f, 15.f, 15.f},
                                        {100.f, 10.f, 10.f},
                                        {10.f, 10.f, 10.f},
                                        false},
                      StaticOverlapCase{"MultiCellStaticColliderProducesOneRecord",
                                        5.f,
                                        {-120.f, -120.f, -120.f},
                                        {120.f, 120.f, 120.f},
                                        {400.f, 0.f, 0.f},
                                        {}},
                      StaticOverlapCase{"MultiCellEntityProducesOneStaticRecord",
                                        120.f,
                                        {-5.f, -5.f, -5.f},
                                        {5.f, 5.f, 5.f},
                                        {400.f, 0.f, 0.f},
                                        {10.f, 0.f, 0.f}}),
    [](auto const& test) { return test.param.name; });

TEST(EntityAABBOverlaps, MultipleMovedEntitiesProduceDistinctStaticRecords) {
    OverlapFixture fixture;
    fixture.static_bounds.add({-20.f, -20.f, -20.f}, {20.f, 20.f, 20.f});
    auto const first{fixture.spawn({{-100.f, 0.f, 0.f}})};
    auto const second{fixture.spawn({{100.f, 0.f, 0.f}})};
    fixture.finish_spawning();

    fixture.run_tick({{first, {-10.f, 0.f, 0.f}}, {second, {10.f, 0.f, 0.f}}});

    EXPECT_TRUE(std::ranges::is_permutation(fixture.static_overlaps, std::array{first, second}));
}

TEST(EntityAABBOverlaps, RotationOnlyMovementUsesConservativeBounds) {
    OverlapFixture fixture{{{40.f, 5.f, 5.f}}, {{30.f, 0.f, 0.f}}, {{5.f, 5.f, 5.f}}};
    fixture.static_bounds.add({-5.f, 55.f, -5.f}, {5.f, 65.f, 5.f});
    auto const rotated{fixture.spawn({{0.f, 0.f, 0.f}})};
    auto const stationary{fixture.spawn({{0.f, 60.f, 0.f}}, EntityType::Turret)};
    fixture.finish_spawning();

    fixture.run_tick({{rotated, {}, Rotator3f{0.f, 90.f, 0.f}}});

    check_single_pair(fixture.entity_overlaps.const_view(), rotated, stationary);
    ASSERT_EQ(fixture.static_overlaps.num(), 1u);
    EXPECT_EQ(fixture.static_overlaps[0], rotated);
}

} // namespace tests

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
