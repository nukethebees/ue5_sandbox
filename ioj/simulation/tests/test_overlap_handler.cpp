#include "support/collision_agent_storage.h"
#include "support/simulation_test_support.h"
#include <ioj/sim/collision/overlap_response_config.h>
#include <ioj/sim/overlap_handler.h>

#include <array>

namespace ioj::sim::tests {

void add_overlap(collision::EntityEntityOverlaps& overlaps, EntityId first, EntityId second) {
    auto const index{overlaps.num()};
    overlaps.add_defaulted(1);
    auto const columns{overlaps.view()};
    columns.first_entities()[index] = first;
    columns.second_entities()[index] = second;
}

TEST(OverlapHandler, QueuesEnvironmentalDamageForEachOverlapParticipant) {

    CollisionAgentStorage owners;
    auto const capital{owners.spawn(EntityType::CapitalShip)};
    auto const fighter{owners.spawn(EntityType::Fighter)};
    auto const turret{owners.spawn(EntityType::Turret)};
    owners.publish();

    collision::EntityEntityOverlaps entity_overlaps;
    add_overlap(entity_overlaps, capital, fighter);
    add_overlap(entity_overlaps, fighter, turret);
    std::array const static_overlaps{fighter};

    OverlapHandler handler{Positive<Health::value_type>::make(37)};
    handler.handle(entity_overlaps.const_view(), static_overlaps, owners.damage_queue);

    auto const damage{owners.damage_queue.all_events().const_view()};
    EXPECT_EQ(damage.num(), 5) << "Every overlap endpoint queues damage";
    std::int32_t capital_count{};
    std::int32_t fighter_count{};
    std::int32_t turret_count{};
    auto const damage_count{damage.num()};
    auto const damaged_entities{damage.damaged_entities()};
    auto const damage_amounts{damage.damage_amounts()};
    auto const instigators{damage.instigators()};
    for (std::uint32_t index{}; index < damage_count; ++index) {
        EXPECT_EQ(damage_amounts[index], 37) << "Configured overlap damage is used";
        EXPECT_TRUE(!instigators[index].is_valid()) << "Overlap damage has no combat instigator";
        capital_count += damaged_entities[index] == capital ? 1 : 0;
        fighter_count += damaged_entities[index] == fighter ? 1 : 0;
        turret_count += damaged_entities[index] == turret ? 1 : 0;
    }
    EXPECT_EQ(capital_count, 1) << "Capital receives its pair contribution";
    EXPECT_EQ(fighter_count, 3) << "Fighter receives all three contributions";
    EXPECT_EQ(turret_count, 1) << "Turret receives its pair contribution";
}

} // namespace ioj::sim::tests
