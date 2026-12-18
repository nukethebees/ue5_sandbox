#include "support/collision_agent_storage.h"
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/vectors3f.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace ioj::sim::tests {
TEST(EntityTables, ResolvesArbitraryIdsInCallerOrder) {
    CollisionAgentStorage owners;
    auto const fighter{owners.spawn(EntityType::Fighter, {1, 0, 0})};
    auto const retired{owners.spawn(EntityType::Fighter)};
    auto const capital{owners.spawn(EntityType::CapitalShip, {2, 0, 0})};
    owners.entity_tables.remove({&retired, 1});
    std::array const ids{fighter, EntityId{}, capital, fighter, retired};
    std::array<std::uint32_t, ids.size()> order;
    std::array<EntityId, ids.size()> sorted;
    Vectors3f locations;
    locations.set_num(ids.size());
    gather_motion(owners.entity_tables,
                  owners.player,
                  group_entity_ids(ids, sorted, order),
                  locations.view().resolve());
    EXPECT_TRUE(
        std::ranges::equal(locations.const_view().xs(), std::array{1.f, 0.f, 2.f, 1.f, 0.f}));
}

} // namespace ioj::sim::tests
