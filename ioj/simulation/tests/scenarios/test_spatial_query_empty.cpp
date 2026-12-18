#include "../support/collision_agent_storage.h"
#include "../support/simulation_test_support.h"
#include <ioj/sim/collision/spatial_query_manager.h>

#include <algorithm>
#include <array>
#include <span>

namespace ioj::sim {
TEST(WorldlessSpaceGameSimulation, SpatialQueryTeamAndInclusiveRadiusFiltering) {
    auto const config{tests::make_fixture()};

    auto data{tests::make_simulation_data(config)};
    tests::CollisionAgentStorage owners;
    auto const ignored_origin{owners.spawn(EntityType::CapitalShip, {}, {}, 100, Team::Blue)};
    auto const friendly{
        owners.spawn(EntityType::CapitalShip, {{500.f, 0.f, 0.f}}, {}, 100, Team::Blue)};
    auto const boundary_enemy{
        owners.spawn(EntityType::CapitalShip, {{1000.f, 0.f, 0.f}}, {}, 100, Team::Red)};
    owners.spawn(EntityType::CapitalShip, {{1000.1f, 0.f, 0.f}}, {}, 100, Team::Red);
    SpatialQueryManager queries{data.collision.grid_spec, data.collision.entity_bounds};
    owners.publish();
    owners.refresh(queries);
    std::array<EntityId, 4> results;
    auto const count{queries.collect_non_team_entities_in_range(owners.entity_tables,
                                                                owners.player_spatial(),
                                                                Vector3f{0.f, 0.f, 0.f},
                                                                Team::Blue,
                                                                1000.f,
                                                                results)};
    EXPECT_EQ(count, 1) << "Only one enemy is within the inclusive radius";
    if (count == 1) {
        EXPECT_EQ(boundary_enemy, results[0]) << "Boundary enemy is included";
    }

    std::array<EntityId, 4> ids;
    auto const type_count{queries.collect_entities_of_type_in_range(owners.entity_tables,
                                                                    owners.player_spatial(),
                                                                    Vector3f{0.f, 0.f, 0.f},
                                                                    EntityType::CapitalShip,
                                                                    1000.f,
                                                                    ignored_origin,
                                                                    ids)};
    ASSERT_EQ(type_count, 2);
    EXPECT_TRUE(std::ranges::is_permutation(std::span{ids}.first<2>(),
                                            std::array{friendly, boundary_enemy}));
}

}
