#include "support/simulation_test_support.h"
#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/sim/spinners/sim.h>
#include <ioj/tick_countdown.h>
#include <ioj/vectors3f.h>

namespace ioj::sim::spinners {
struct SpinnerSpawnTestAccess {
    static void spawn(Sim& simulation,
                      vectors3f::ConstView locations,
                      std::span<float const> yaws,
                      std::span<NonNegative<std::int32_t> const> fire_points,
                      SpawnContext context) {
        simulation.spawn_instances(locations, yaws, fire_points, context);
    }
    static auto entities(Sim& simulation) -> Sim::EntityStorage& { return simulation.entities_; }
    static void tick_cooldowns(Sim& simulation, EntityTables& tables, SimClock const& clock) {
        simulation.prepare_tick(0.f, tables, clock);
    }
    static void set_cooldown(Sim& simulation, std::int16_t const ticks) {
        simulation.cooldown_restart_ticks_ = NonNegative<std::int16_t>::make(ticks);
    }
    static void rotate(Sim& simulation, float const yaw_delta, lasers::Sim& laser_simulation) {
        simulation.planned_yaw_delta_ = yaw_delta;
        ActionInputs const inputs{laser_simulation};
        simulation.apply_movement(inputs);
    }
    static auto cooldowns(Sim& simulation) -> TickCountdownView<std::int16_t> {
        return {simulation.entities_.view().laser_cooldowns(), simulation.cooldown_restart_ticks_};
    }
};
}

namespace ioj::sim::tests {

TEST(SpinnerSpawning, RepeatedAppendsPreserveRowsAndCooldowns) {

    using Access = spinners::SpinnerSpawnTestAccess;
    SimClock clock;
    EntityLedger ledger;
    EntityTables tables{};
    lasers::Sim lasers;
    spinners::Sim simulation{tables};
    SpawnContext const spawn_context{tables, ledger, clock};
    auto& entity_storage{Access::entities(simulation)};
    Access::set_cooldown(simulation, 23);

    Vectors3f locations;
    locations.add_defaulted(3);
    locations.set(0, Vector3f{{1.f, 2.f, 3.f}});
    locations.set(1, Vector3f{{4.f, 5.f, 6.f}});
    locations.set(2, Vector3f{{7.f, 8.f, 9.f}});
    std::vector<float> const yaws{10.f, 20.f, 30.f};
    std::vector<NonNegative<std::int32_t>> const fire_points{
        NonNegative<std::int32_t>{2}, NonNegative<std::int32_t>{0}, NonNegative<std::int32_t>{1}};
    Access::spawn(simulation,
                  locations.left(1).const_view().resolve(),
                  std::span{yaws}.first(1),
                  std::span{fire_points}.first(1),
                  spawn_context);
    auto const first_id{entity_storage.const_view().entity_ids()[0]};
    Access::cooldowns(simulation).restart_counter(0);
    Access::tick_cooldowns(simulation, tables, clock);
    auto const first_cooldown{entity_storage.const_view().laser_cooldowns()[0]};

    Access::spawn(simulation,
                  locations.right(2).const_view().resolve(),
                  std::span{yaws}.last(2),
                  std::span{fire_points}.last(2),
                  spawn_context);
    auto const second_id{entity_storage.const_view().entity_ids()[1]};
    Access::cooldowns(simulation).restart_counter(1);
    Access::spawn(simulation, locations.const_view().resolve(), yaws, fire_points, spawn_context);
    Access::spawn(simulation,
                  locations.left(0).const_view().resolve(),
                  std::span{yaws}.first(0),
                  std::span{fire_points}.first(0),
                  spawn_context);

    auto const entities{entity_storage.const_view()};
    entities.validate();
    ASSERT_EQ((6), (simulation.num_instances()));
    ASSERT_TRUE((first_id == entities.entity_ids()[0]));
    ASSERT_TRUE((second_id == entities.entity_ids()[1]));
    ASSERT_EQ((first_cooldown), (entities.laser_cooldowns()[0]));
    ASSERT_EQ((std::int16_t{23}), (entities.laser_cooldowns()[1]));
    auto const count{entities.num()};
    auto const orientations{tables.orientations.const_view<EntityType::TubeSpinner>()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const source_index{i % 3};
        EXPECT_NEAR(
            yaws[source_index], to_rotator(orientations[entities.entity_ids()[i]]).yaw, 0.0001);
        ASSERT_EQ((fire_points[source_index]), (entities.next_fire_point_indices()[i]));
        EXPECT_EQ(locations.const_view()[source_index],
                  tables.locations.const_view<EntityType::TubeSpinner>()[entities.entity_ids()[i]]);
        ASSERT_TRUE((ledger.is_valid_unique_id(entities.entity_ids()[i])));
        for (std::uint32_t j{}; j < i; ++j) {
            ASSERT_TRUE((entities.entity_ids()[i] != entities.entity_ids()[j]));
        }
        if (i >= 2) {
            ASSERT_EQ((std::int16_t{0}), (entities.laser_cooldowns()[i]));
        }
    }
    Access::cooldowns(simulation).restart_counter(5);
    ASSERT_EQ((std::int16_t{23}), (entities.laser_cooldowns()[5]));

    Access::rotate(simulation, 5.f, lasers);
    auto const rotated_entities{entity_storage.const_view()};
    for (std::uint32_t i{}; i < count; ++i) {
        EXPECT_NEAR(
            yaws[i % 3], to_rotator(orientations[rotated_entities.entity_ids()[i]]).yaw, 0.0001);
    }
    integrate_motion(tables, static_cast<float>(clock.tick_period()));
    for (std::uint32_t i{}; i < count; ++i) {
        EXPECT_NEAR(yaws[i % 3] + 5.f,
                    to_rotator(orientations[rotated_entities.entity_ids()[i]]).yaw,
                    0.0001);
    }
}

} // namespace tests
