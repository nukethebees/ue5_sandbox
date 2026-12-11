#include "support/simulation_test_support.h"
#include "support/visible_beams.h"
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/economy_settings.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/infrastructure/resource_type.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <algorithm>
#include <initializer_list>
#include <memory_resource>
#include <string>

namespace ioj::sim::tests {
namespace {
using Archetype = levels::EntityArchetype;

void set_power_ranges(EconomySettings& settings, float generator_range, float relay_range) {
    settings.generator_connection_range = generator_range;
    settings.relay_connection_range = relay_range;
}

auto economic_scenario() -> SimulationScenario {
    SimulationScenario data{make_simulation_data(make_fixture())};
    data.runtime.clock_settings.tick_rate = Frequency::make(10);
    data.runtime.clock_settings.time_scale = PositiveFinite<double>::make(1);
    data.runtime.influence_grid.level_size = {16000.f, 16000.f, 8000.f};
    data.runtime.influence_grid.cell_size = {1000.f, 1000.f, 1000.f};
    data.runtime.economy.link_radius = 10.f;
    data.runtime.economy.link_damage_per_tick = 0;
    set_power_ranges(data.runtime.economy, 60.f, 60.f);
    data.runtime.economy.production_period = 1.f;
    data.runtime.economy.factory_points = 5;
    data.runtime.economy.pickup_points = 2;
    data.runtime.economy.delivery_points = 3;
    data.runtime.economy.transfer_range = 5.f;
    data.runtime.economy.transport_speed = 10000.f;
    for (auto type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_centre(type, {});
        data.runtime.collision.entity_bounds.set_half_extents(type, {1.f, 1.f, 1.f});
    }
    data.runtime.collision.entity_bounds.set_relay_bounds(
        data.runtime.collision.entity_bounds.mesh_bounds(EntityType::PowerNode));
    data.runtime.collision.entity_bounds.set_producer_bounds(
        data.runtime.collision.entity_bounds.mesh_bounds(EntityType::ResourceBuilding));
    return data;
}

auto place(SimulationScenario& data, Archetype type, Team team, Vector3d position)
    -> levels::EntitySpawnDefinition& {
    return data.entities.emplace_back(levels::EntitySpawnDefinition{
        .id = levels::EntityId{"unit-" + std::to_string(data.entities.size())},
        .archetype = type,
        .team = team,
        .position = position,
    });
}

auto place_resource(SimulationScenario& data,
                    Vector3d position,
                    ResourceBuildingMode mode,
                    ResourceType type) -> levels::EntitySpawnDefinition& {
    auto& building{place(data, Archetype::ResourceBuilding, Team::Blue, position)};
    building.resource_building_mode = mode;
    building.resource_type = type;
    return building;
}

void place_jelly_deposit(SimulationScenario& data) {
    data.entities.emplace_back(levels::EntitySpawnDefinition{
        .id = levels::EntityId{"deposit"},
        .archetype = Archetype::ResourceDeposit,
        .resource_type = ResourceType::RoyalJelly,
    });
}

void place_jelly_depot(SimulationScenario& data, Team team, Vector3d position) {
    place(data, Archetype::PowerNode, team, position + Vector3d{0., 40., 0.});
    place(data, Archetype::ResourceBuilding, team, position).resource_type =
        ResourceType::RoyalJelly;
}
}

TEST(Economy, HaulersMineTheSameDepositIndependentlyAndDeliverTheirFullLoads) {
    auto data{economic_scenario()};
    data.runtime.clock_settings.tick_rate = Frequency::make(8);
    data.runtime.economy.hauler_capacity = 4;
    data.runtime.economy.hauler_mining_rate = 2.f;
    data.runtime.economy.deposit_collection_radius = 500.f;
    data.runtime.economy.deposit_delivery_points = 87;
    data.runtime.economy.transport_speed = 100000.f;
    place_jelly_deposit(data);
    place_jelly_depot(data, Team::Blue, {5000., 0., 0.});
    place_jelly_depot(data, Team::Red, {-5000., 0., 0.});
    place(data, Archetype::Transport, Team::Blue, {500., 0., 0.});
    place(data, Archetype::Transport, Team::Red, {-500., 0., 0.});

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const level{simulation.read_access()};
    auto const& economy{level.economy()};
    EntityId const deposit{0, EntityType::ResourceDeposit};
    EntityId const blue{0, EntityType::Transport};
    EntityId const red{1, EntityType::Transport};
    auto const routes{economy.working_routes()};
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(routes[0].producer, deposit);
    EXPECT_EQ(routes[1].producer, deposit);
    EXPECT_NE(routes[0].pickup_position, routes[1].pickup_position);

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(3 * dt);
    for (auto hauler : {blue, red}) {
        EXPECT_EQ(economy.cargo_quantity(hauler), 0u);
    }

    simulation.advance(5 * dt);
    auto const positions{level.entity_tables().locations.const_view<EntityType::Transport>()};
    for (auto hauler : {blue, red}) {
        EXPECT_EQ(economy.cargo_quantity(hauler), 2u);
        auto const destination{economy.transport_destination(hauler, Vector3d{positions[hauler]})};
        ASSERT_TRUE(destination);
        EXPECT_EQ(destination->entity, deposit);
    }
    EXPECT_EQ(positions[blue], (Vector3f{500.f, 0.f, 0.f}));
    EXPECT_EQ(positions[red], (Vector3f{-500.f, 0.f, 0.f}));

    Economy::ResourceTotals loads{};
    for (auto team : {Team::Blue, Team::Red}) {
        loads[team, ResourceType::RoyalJelly] = 2;
        auto const stats{simulation.task_manager().economic_stats()[team]};
        EXPECT_EQ(stats.working_routes, 1u);
        // Sixteen mining ticks, one movement tick each way and one delivery tick.
        EXPECT_NEAR(stats.points_per_minute, 4. * 87. * 60. / (19 * dt), .01);
    }
    EXPECT_EQ(economy.transit_totals(level.infrastructure()), loads);

    simulation.advance(8 * dt);
    for (auto team : {Team::Blue, Team::Red}) {
        loads[team, ResourceType::RoyalJelly] = 4;
        EXPECT_EQ(simulation.points(team), 0);
    }
    EXPECT_EQ(economy.transit_totals(level.infrastructure()), loads);
    EXPECT_EQ(economy.delivered_totals(), Economy::ResourceTotals{});
    EXPECT_EQ(economy.resource_totals(level.infrastructure()), Economy::ResourceTotals{});

    simulation.advance(2 * dt);
    for (auto team : {Team::Blue, Team::Red}) {
        EXPECT_EQ(simulation.points(team), 4 * 87);
    }
    EXPECT_EQ(economy.transit_totals(level.infrastructure()), Economy::ResourceTotals{});
    EXPECT_EQ(economy.delivered_totals(), loads);
    EXPECT_EQ(economy.resource_totals(level.infrastructure()), loads);

    simulation.advance(19 * dt);
    for (auto team : {Team::Blue, Team::Red}) {
        loads[team, ResourceType::RoyalJelly] = 8;
        EXPECT_EQ(simulation.points(team), 8 * 87);
    }
    EXPECT_EQ(economy.delivered_totals(), loads);
}

TEST(Economy, ContestedCargoSurvivesPowerLossAndIsLostWithItsCarrier) {
    for (bool const destroy_hauler : {false, true}) {
        SCOPED_TRACE(destroy_hauler);
        auto data{economic_scenario()};
        data.runtime.clock_settings.tick_rate = Frequency::make(8);
        data.runtime.economy.hauler_capacity = 3;
        data.runtime.economy.hauler_mining_rate = 2.f;
        data.runtime.economy.deposit_collection_radius = 500.f;
        data.runtime.economy.deposit_delivery_points = 87;
        place_jelly_deposit(data);
        place_jelly_depot(data, Team::Blue, {4000., 0., 0.});
        place(data, Archetype::PowerNode, Team::Blue, {4000., -40., 0.}).spawn_time_seconds =
            NonNegativeFinite<double>::make(4.);
        place(data, Archetype::Transport, Team::Blue, {0., 0., 300.});

        LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
        auto const level{simulation.read_access()};
        auto const& economy{level.economy()};
        EntityId const hauler{0, EntityType::Transport};
        simulation.start();
        auto const dt{simulation.clock().tick_period()};
        simulation.advance(1.5);
        ASSERT_EQ(economy.cargo_quantity(hauler), 3u);
        Economy::ResourceTotals load{};
        load[Team::Blue, ResourceType::RoyalJelly] = 3;
        ASSERT_EQ(economy.transit_totals(level.infrastructure()), load);

        auto& damage{LevelSimTestAccess::damage_queue(simulation)};
        damage.add(EntityId{0, EntityType::PowerNode}, 1000000, {});
        simulation.advance(2 * dt);
        EXPECT_FALSE(economy.powered(EntityId{0, EntityType::ResourceBuilding}));
        EXPECT_EQ(economy.transit_totals(level.infrastructure()), load);
        EXPECT_EQ(simulation.points(Team::Blue), 0);
        if (destroy_hauler) {
            damage.add(hauler, 1000000, {});
        }
        simulation.advance(3.);
        EXPECT_TRUE(economy.powered(EntityId{0, EntityType::ResourceBuilding}));
        EXPECT_EQ(economy.transit_totals(level.infrastructure()), Economy::ResourceTotals{});
        EXPECT_EQ(economy.resource_totals(level.infrastructure()),
                  destroy_hauler ? Economy::ResourceTotals{} : load);
        EXPECT_EQ(economy.delivered_totals(), destroy_hauler ? Economy::ResourceTotals{} : load);
        EXPECT_EQ(simulation.points(Team::Blue), destroy_hauler ? 0 : 3 * 87);
    }
}

TEST(Economy, RelayChainPowersOneTeamAndStopsAfterBothGeneratorsDie) {
    auto data{economic_scenario()};
    set_power_ranges(data.runtime.economy, 21.f, 11.f);
    auto& geometry{data.runtime.entity_geometry};
    geometry.generator_power_out_socket.location = {0., 2., 0.};
    geometry.relay_power_out_socket.location = {0., 2., 0.};
    geometry.relay_power_in_socket.location = {0., 3., 0.};
    geometry.points_factory_power_socket.location = {0., 0., 1.};
    constexpr int count{258};
    constexpr int second_generator{5};
    for (int i{count - 1}; i >= 0; --i) {
        auto& node{place(data, Archetype::PowerNode, Team::Blue, {10. * i, 0., 0.})};
        node.power_node_mode =
            i == 0 || i == second_generator ? PowerNodeMode::Generator : PowerNodeMode::Relay;
    }
    place(data, Archetype::PointsFactory, Team::Blue, {2570., 5., 0.});
    place(data, Archetype::PointsFactory, Team::Green, {2570., -3., 0.});
    data.runtime.relationships.set(Team::Green, Team::Blue, TeamRelation::Friendly);
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const& economy{simulation.read_access().economy()};
    auto const links{visible_beams(simulation, beams::BeamStyle::Power)};
    EXPECT_EQ(links.size(), count + 3);
    auto const has_link = [&](Vector3f start, Vector3f end) {
        return std::ranges::any_of(
            links, [&](auto const& link) { return link.start == start && link.end == end; });
    };
    EXPECT_TRUE(has_link({0.f, 2.f, 0.f}, {10.f, 3.f, 0.f}));
    EXPECT_TRUE(has_link({0.f, 2.f, 0.f}, {20.f, 3.f, 0.f}));
    EXPECT_TRUE(has_link({20.f, 2.f, 0.f}, {10.f, 3.f, 0.f}));
    EXPECT_TRUE(has_link({30.f, 2.f, 0.f}, {20.f, 3.f, 0.f}));
    EXPECT_TRUE(has_link({40.f, 2.f, 0.f}, {30.f, 3.f, 0.f}));
    EXPECT_TRUE(has_link({2570.f, 2.f, 0.f}, {2570.f, 5.f, 1.f}));
    EXPECT_TRUE(economy.powered(EntityId{0, EntityType::PointsFactory}));
    EXPECT_FALSE(economy.powered(EntityId{1, EntityType::PointsFactory}));
    simulation.start();
    simulation.advance(1.);
    EXPECT_EQ(simulation.points(Team::Blue), 5);
    EXPECT_EQ(simulation.points(Team::Green), 0);
    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    damage.add(EntityId{count - 1, EntityType::PowerNode}, 1000000, {});
    damage.add(EntityId{count - 1 - second_generator, EntityType::PowerNode}, 1000000, {});
    simulation.advance(1.);
    EXPECT_TRUE(visible_beams(simulation, beams::BeamStyle::Power).empty());
    EXPECT_EQ(simulation.points(Team::Blue), 5);
}

TEST(Economy, RelayRangeExtendsPowerOnlyAfterAGeneratorReachesItsInput) {
    auto data{economic_scenario()};
    set_power_ranges(data.runtime.economy, 10.f, 150.f);
    data.runtime.entity_geometry.relay_power_in_socket.location = {10., 0., 0.};
    place(data, Archetype::PowerNode, Team::Blue, {});
    place(data, Archetype::PowerNode, Team::Blue, {100., 0., 0.}).power_node_mode =
        PowerNodeMode::Relay;
    place(data, Archetype::PowerNode, Team::Blue, {240., 0., 0.}).power_node_mode =
        PowerNodeMode::Relay;
    place(data, Archetype::PointsFactory, Team::Blue, {385., 4., 0.});
    auto& generator{place(data, Archetype::PowerNode, Team::Blue, {120., 0., 0.})};
    generator.spawn_time_seconds = NonNegativeFinite<double>::make(.5);

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const& economy{simulation.read_access().economy()};
    EntityId const sending_relay{1, EntityType::PowerNode};
    EntityId const receiving_relay{2, EntityType::PowerNode};
    EntityId const factory{0, EntityType::PointsFactory};
    EXPECT_TRUE(economy.powered(EntityId{0, EntityType::PowerNode}));
    EXPECT_FALSE(economy.powered(sending_relay));
    EXPECT_FALSE(economy.powered(receiving_relay));
    EXPECT_FALSE(economy.powered(factory));
    EXPECT_TRUE(visible_beams(simulation, beams::BeamStyle::Power).empty());

    simulation.start();
    simulation.advance(1.);
    ASSERT_TRUE(economy.powered(sending_relay));
    ASSERT_TRUE(economy.powered(receiving_relay));
    EXPECT_TRUE(economy.powered(factory));
    EXPECT_EQ(economy.generator_hops(sending_relay), 1u);
    EXPECT_EQ(economy.generator_hops(receiving_relay), 2u);
    auto const links{visible_beams(simulation, beams::BeamStyle::Power)};
    auto const has_link = [&](Vector3f start, Vector3f end) {
        return std::ranges::any_of(
            links, [&](auto const& link) { return link.start == start && link.end == end; });
    };
    EXPECT_TRUE(has_link({120.f, 0.f, 0.f}, {110.f, 0.f, 0.f}));
    EXPECT_TRUE(has_link({100.f, 0.f, 0.f}, {250.f, 0.f, 0.f}));
    EXPECT_TRUE(has_link({240.f, 0.f, 0.f}, {385.f, 4.f, 0.f}));

    LevelSimTestAccess::damage_queue(simulation).add(sending_relay, 1000000, {});
    simulation.advance(2 * simulation.clock().tick_period());
    EXPECT_FALSE(economy.powered(receiving_relay));
    EXPECT_FALSE(economy.powered(factory));
}

TEST(Economy, EmptyHaulerWaitsForPoweredConsumerThenDeliversOnce) {
    auto data{economic_scenario()};
    place(data, Archetype::PowerNode, Team::Blue, {-500., 40., 0.});
    auto& delayed{place(data, Archetype::PowerNode, Team::Blue, {500., 40., 0.})};
    delayed.spawn_time_seconds = NonNegativeFinite<double>::make(1.);
    place(data, Archetype::ResourceBuilding, Team::Blue, {-500., 0., 0.}).resource_building_mode =
        ResourceBuildingMode::Producer;
    place(data, Archetype::ResourceBuilding, Team::Blue, {500., 0., 0.});
    place(data, Archetype::Transport, Team::Blue, {-500., 4., 0.});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(9 * dt);
    EXPECT_EQ(simulation.points(Team::Blue), 0);
    EXPECT_TRUE(simulation.read_access().economy().working_routes().empty());
    auto const position{
        simulation.entity_tables()
            .locations.const_view<EntityType::Transport>()[EntityId{0, EntityType::Transport}]};
    EXPECT_FLOAT_EQ(position.x(), -500.f);
    for (int tick{}; tick < 8 && simulation.points(Team::Blue) < 5; ++tick) {
        simulation.advance(dt);
    }
    EXPECT_EQ(simulation.read_access().economy().working_routes().size(), 1u);
    EXPECT_EQ(simulation.points(Team::Blue), 5);
}

TEST(Economy, LoadedHaulerWaitsForMatchingPoweredReplacementAfterRouteLoss) {
    for (auto failed_type : {EntityType::PowerNode, EntityType::ResourceBuilding}) {
        SCOPED_TRACE(to_serialized_string(failed_type));
        auto data{economic_scenario()};
        data.runtime.economy.transport_speed = 1000.f;
        place(data, Archetype::PowerNode, Team::Blue, {0., 40., 0.});
        place(data, Archetype::PowerNode, Team::Blue, {500., 40., 0.});
        place(data, Archetype::PowerNode, Team::Blue, {900., 40., 0.}).spawn_time_seconds =
            NonNegativeFinite<double>::make(1.5);
        place_resource(data, {}, ResourceBuildingMode::Producer, ResourceType::Wax);
        place_resource(data, {500., 0., 0.}, ResourceBuildingMode::Consumer, ResourceType::Wax);
        place_resource(data, {900., 0., 0.}, ResourceBuildingMode::Consumer, ResourceType::Wax);
        place_resource(data, {20., 0., 0.}, ResourceBuildingMode::Consumer, ResourceType::Pollen);
        place_resource(data, {30., 0., 0.}, ResourceBuildingMode::Producer, ResourceType::Pollen)
            .spawn_time_seconds = NonNegativeFinite<double>::make(.5);
        place(data, Archetype::Transport, Team::Blue, {0., 4., 0.});

        LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
        simulation.start();
        auto const dt{simulation.clock().tick_period()};
        simulation.advance(dt);
        ASSERT_EQ(simulation.points(Team::Blue), 2);
        auto const level{simulation.read_access()};
        auto const& economy{level.economy()};
        EXPECT_EQ(economy.cargo_quantity(EntityId{0, EntityType::Transport}), 1u);
        auto const totals{[&] { return economy.resource_totals(level.infrastructure()); }};
        EXPECT_EQ(totals(), Economy::ResourceTotals{});
        LevelSimTestAccess::damage_queue(simulation).add(EntityId{1, failed_type}, 1000000, {});
        simulation.advance(12 * dt);
        EXPECT_EQ(simulation.points(Team::Blue), 2);
        EXPECT_TRUE(simulation.read_access().economy().working_routes().empty());

        for (int tick{}; tick < 20 && simulation.points(Team::Blue) < 5; ++tick) {
            simulation.advance(dt);
        }
        EXPECT_EQ(simulation.points(Team::Blue), 5);
        auto const ship_position{
            simulation.entity_tables()
                .locations.const_view<EntityType::Transport>()[EntityId{0, EntityType::Transport}]};
        EXPECT_NEAR(ship_position.x(), 900., 5.01);
        EntityId const receiver{2, EntityType::ResourceBuilding};
        EXPECT_EQ(economy.stored_quantity(receiver), 1u);
        Economy::ResourceTotals expected{};
        expected[Team::Blue, ResourceType::Wax] = 1;
        EXPECT_EQ(totals(), expected);

        auto& damage{LevelSimTestAccess::damage_queue(simulation)};
        damage.add(EntityId{2, EntityType::PowerNode}, 1000000, {});
        simulation.advance(2 * dt);
        EXPECT_FALSE(economy.powered(receiver));
        EXPECT_EQ(totals(), expected);

        damage.add(receiver, 1000000, {});
        simulation.advance(dt);
        EXPECT_EQ(totals(), Economy::ResourceTotals{});
    }
}

TEST(Economy, HaulersUseDistinctMatchingRoutesBeforeSharingOne) {
    auto data{economic_scenario()};
    place(data, Archetype::PowerNode, Team::Blue, {0., 40., 0.});
    place(data, Archetype::PowerNode, Team::Blue, {900., 40., 0.});
    place_resource(data, {}, ResourceBuildingMode::Producer, ResourceType::Honey);
    place_resource(data, {10., 0., 0.}, ResourceBuildingMode::Consumer, ResourceType::RoyalJelly);
    place_resource(data, {900., 0., 0.}, ResourceBuildingMode::Producer, ResourceType::RoyalJelly);
    place_resource(data, {910., 0., 0.}, ResourceBuildingMode::Consumer, ResourceType::Honey);
    for (int i{}; i < 2; ++i) {
        place(data, Archetype::Transport, Team::Blue, {0., 3. * i, 0.});
    }
    place(data, Archetype::Transport, Team::Blue, {0., 8., 0.}).spawn_time_seconds =
        NonNegativeFinite<double>::make(.5);
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    auto const& economy{simulation.read_access().economy()};
    {
        auto const routes{economy.working_routes()};
        ASSERT_EQ(routes.size(), 2u);
        EXPECT_NE(routes[0].hauler, routes[1].hauler);
        EXPECT_NE(routes[0].producer, routes[1].producer);
        EXPECT_NE(routes[0].consumer, routes[1].consumer);
    }
    simulation.advance(6 * dt);
    auto const routes{economy.working_routes()};
    ASSERT_EQ(routes.size(), 3u);
    std::size_t shorter_routes{};
    for (auto const& route : routes) {
        auto const honey{route.producer == EntityId{0, EntityType::ResourceBuilding} &&
                         route.consumer == EntityId{3, EntityType::ResourceBuilding}};
        auto const jelly{route.producer == EntityId{2, EntityType::ResourceBuilding} &&
                         route.consumer == EntityId{1, EntityType::ResourceBuilding}};
        EXPECT_TRUE(honey || jelly);
        shorter_routes += jelly ? 1u : 0u;
    }
    EXPECT_EQ(shorter_routes, 2u);
}

TEST(Economy, TurretCanFireImmediatelyAfterPowerReturns) {
    auto data{economic_scenario()};
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    data.runtime.turrets.fire_point_offset = {5.f, 0.f, 0.f};
    data.runtime.turrets.laser.rounds_per_minute = PositiveFinite<float>::make(1.f);
    for (std::uint32_t i{}; i < 257; ++i) {
        add_turret_spawn(data, {40000.f + static_cast<float>(i) * 10.f, 0.f, 0.f}, {}, Team::Blue);
    }
    add_turret_spawn(data, {}, {}, Team::Blue, {}, NonNegative<std::int32_t>::make(0));
    EntityId const tail{257, EntityType::Turret};
    place(data, Archetype::PointsFactory, Team::Red, {500., 0., 0.});
    place(data, Archetype::PowerNode, Team::Blue, {0., 40., 0.});
    place(data, Archetype::PowerNode, Team::Blue, {0., -40., 0.}).spawn_time_seconds =
        NonNegativeFinite<double>::make(.6);
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    EXPECT_FALSE(simulation.read_access().economy().powered(EntityId{256, EntityType::Turret}));
    EXPECT_TRUE(simulation.read_access().economy().powered(tail));
    ASSERT_GT(simulation.turrets().get_entities().laser_cooldowns()[257], dt);
    // Thinking queues the shot; the next Preparation publishes the projectile.
    simulation.advance(dt);
    ASSERT_EQ(simulation.lasers().get_number_spawned(), 1);
    LevelSimTestAccess::damage_queue(simulation)
        .add(EntityId{0, EntityType::PowerNode}, 1000000, {});
    simulation.advance(dt);
    simulation.advance(dt);
    EXPECT_FALSE(simulation.read_access().economy().powered(tail));
    EXPECT_FALSE(simulation.turrets().get_entities().target_ids()[257].is_valid());
    EXPECT_EQ(simulation.lasers().get_number_spawned(), 1);
    for (int tick{}; tick < 8; ++tick) {
        simulation.advance(dt);
        if (simulation.read_access().economy().powered(tail)) {
            EXPECT_GT(simulation.turrets().get_entities().laser_cooldowns()[257], dt);
            simulation.advance(dt);
            EXPECT_EQ(simulation.lasers().get_number_spawned(), 2);
            return;
        }
    }
    FAIL() << "Replacement generator did not restore power";
}

TEST(Economy, FastFriendlyTransportCrossingCableTakesOneHit) {
    auto data{economic_scenario()};
    data.runtime.economy.link_damage_per_tick = 9;
    data.runtime.economy.power_link_check_interval_ticks = 1;
    set_power_ranges(data.runtime.economy, 1000.f, 1100.f);
    data.runtime.entity_geometry.generator_power_out_socket.location = {3., 0., 100.};
    data.runtime.entity_geometry.relay_power_in_socket.location = {7., 0., 100.};
    data.runtime.entity_geometry.relay_power_out_socket.location = {0., 0., -100.};
    data.runtime.entity_geometry.resource_building_power_socket.location = {0., 0., 500.};
    place(data, Archetype::PowerNode, Team::Blue, {-400., 0., 0.}).rotation = {0., 90., 0.};
    auto& relay{place(data, Archetype::PowerNode, Team::Blue, {400., 0., 0.})};
    relay.power_node_mode = PowerNodeMode::Relay;
    relay.rotation = {0., -90., 0.};
    place(data, Archetype::ResourceBuilding, Team::Blue, {0., 400., 100.}).resource_building_mode =
        ResourceBuildingMode::Producer;
    place(data, Archetype::ResourceBuilding, Team::Blue, {500., 400., 100.});
    auto& transport{place(data, Archetype::Transport, Team::Blue, {0., -400., 100.})};
    transport.health = settings::PositiveHealth{Health{100}};
    transport.spawn_time_seconds = NonNegativeFinite<double>::make(.1);
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const links{visible_beams(simulation, beams::BeamStyle::Power)};
    ASSERT_EQ(links.size(), 3u);
    EXPECT_NEAR(links.front().start.y(), 3.f, .001f);
    EXPECT_NEAR(links.front().end.y(), -7.f, .001f);
    simulation.start();
    auto const level{simulation.read_access()};
    ASSERT_TRUE(level.infrastructure().ids(EntityType::Transport).empty());
    for (int tick{}; tick < 3 && level.infrastructure().ids(EntityType::Transport).empty();
         ++tick) {
        simulation.advance(simulation.clock().tick_period());
    }
    ASSERT_EQ(level.infrastructure().ids(EntityType::Transport).size(), 1u);
    EntityId const ship{0, EntityType::Transport};
    auto const& tables{simulation.entity_tables()};
    EXPECT_GT(tables.locations.const_view<EntityType::Transport>()[ship].y(), 380.);
    EXPECT_EQ(tables.health.const_view<EntityType::Transport>().health(ship), Health{91});
}

TEST(Economy, TurretSupplyHasNarrowerCollisionThanNetworkAndFactoryLinks) {
    auto data{economic_scenario()};
    data.runtime.economy.link_radius = 50.f;
    data.runtime.economy.turret_link_radius = 10.f;
    data.runtime.economy.link_damage_per_tick = 9;
    data.runtime.economy.power_link_check_interval_ticks = 3;
    set_power_ranges(data.runtime.economy, 410.f, 410.f);
    place(data, Archetype::PowerNode, Team::Blue, {});
    place(data, Archetype::PowerNode, Team::Blue, {-400., 0., 0.}).power_node_mode =
        PowerNodeMode::Relay;
    place(data, Archetype::PointsFactory, Team::Blue, {0., 400., 0.});
    add_turret_spawn(data, {400.f, 0.f, 0.f}, {}, Team::Blue);
    for (auto position : {Vector3d{200., 5., 0.},
                          Vector3d{200., 30., 0.},
                          Vector3d{30., 200., 0.},
                          Vector3d{-200., 30., 0.}}) {
        place(data, Archetype::Transport, Team::Blue, position).health =
            settings::PositiveHealth{Health{100}};
    }

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const power{visible_beams(simulation, beams::BeamStyle::Power)};
    auto const supplies{visible_beams(simulation, beams::BeamStyle::TurretSupply)};
    ASSERT_EQ(power.size(), 2u);
    EXPECT_EQ(power[0].radius, 50.f);
    EXPECT_EQ(power[1].radius, 50.f);
    ASSERT_EQ(supplies.size(), 1u);
    EXPECT_EQ(supplies.front().radius, 10.f);

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    auto const health{simulation.entity_tables().health.const_view<EntityType::Transport>()};
    auto const ship_health{
        [&](std::uint32_t slot) { return health.health(EntityId{slot, EntityType::Transport}); }};
    for (int tick{1}; tick <= 3; ++tick) {
        simulation.advance(dt);
        EXPECT_EQ(ship_health(0).value() + ship_health(2).value() + ship_health(3).value(),
                  300 - tick * 9);
    }
    EXPECT_EQ(ship_health(0), Health{91});
    EXPECT_EQ(ship_health(1), Health{100});
    EXPECT_EQ(ship_health(2), Health{91});
    EXPECT_EQ(ship_health(3), Health{91});

    LevelSimTestAccess::damage_queue(simulation)
        .add(EntityId{0, EntityType::PowerNode}, 1000000, {});
    simulation.advance(dt);
    auto const last_powered_health{ship_health(0)};
    simulation.advance(dt);
    EXPECT_TRUE(visible_beams(simulation, beams::BeamStyle::TurretSupply).empty());
    EXPECT_TRUE(visible_beams(simulation, beams::BeamStyle::Power).empty());
    EXPECT_EQ(ship_health(0), last_powered_health);
}

TEST(Economy, DefenceReservesNearestSquadBeforeSendingDistantSquadToAttack) {
    auto data{economic_scenario()};
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    data.runtime.influence_grid.level_size = {400000.f, 400000.f, 40000.f};
    data.runtime.influence_grid.cell_size = {10000.f, 10000.f, 10000.f};
    place(data, Archetype::PowerNode, Team::Blue, {0., 40., 0.});
    place(data, Archetype::PointsFactory, Team::Blue, {});
    place(data, Archetype::Fighter, Team::Blue, {500., 0., 0.});
    place(data, Archetype::Fighter, Team::Blue, {90000., 0., 0.});
    place(data, Archetype::Transport, Team::Red, {80000., 1000., 0.});
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    auto const instructions{simulation.entity_tables()
                                .executors.const_view<EntityType::Fighter>()
                                .current_instructions};
    auto const& manager{simulation.task_manager()};
    EXPECT_EQ(manager.instruction(instructions[0]).kind(), tasks::InstructionKind::MoveTo);
    ASSERT_EQ(manager.instruction(instructions[1]).kind(), tasks::InstructionKind::Kill);
    EXPECT_EQ(manager.instruction(instructions[1]).kill(), (EntityId{0, EntityType::Transport}));
}

TEST(Economy, FighterInterceptsHostileShipmentUnlessAScriptedTargetTakesPriority) {
    for (auto relation : {TeamRelation::Hostile, TeamRelation::Neutral}) {
        for (bool const scripted : {false, true}) {
            SCOPED_TRACE(scripted);
            SCOPED_TRACE(to_serialized_string(relation));
            auto data{economic_scenario()};
            data.runtime.relationships.set(Team::Blue, Team::Red, relation);
            data.runtime.relationships.set(Team::Blue, Team::Green, TeamRelation::Hostile);
            data.runtime.economy.hauler_capacity = 4;
            data.runtime.economy.hauler_mining_rate = 2.f;
            data.runtime.economy.deposit_delivery_points = 87;
            place_jelly_deposit(data);
            place_jelly_depot(data, Team::Red, {200000., 0., 0.});
            place(data, Archetype::Transport, Team::Red, {0., 0., 200.});
            auto const other_target{
                place(data, Archetype::Transport, Team::Green, {2000., 2000., 0.}).id};
            // The first allocation with a blue fighter sees the red hauler on its return leg.
            place(data, Archetype::Fighter, Team::Blue, {2000., 2500., 0.}).spawn_time_seconds =
                NonNegativeFinite<double>::make(5.);
            if (scripted) {
                data.logic.expressions = {
                    data.logic.payloads.add(levels::EntityDestroyedExpr{other_target})};
                data.logic.rules = {{0, {data.logic.payloads.add(levels::WinEffect{Team::Blue})}}};
            }

            LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
            simulation.start();
            auto const dt{simulation.clock().tick_period()};
            simulation.advance((1 + tasks::TaskManager::allocation_period_ticks) * dt);
            EntityId const carrier{0, EntityType::Transport};
            ASSERT_EQ(simulation.read_access().economy().shipment_value(carrier), 4 * 87);
            auto const instructions{simulation.entity_tables()
                                        .executors.const_view<EntityType::Fighter>()
                                        .current_instructions};
            auto const order{simulation.task_manager().instruction(instructions[0])};
            ASSERT_EQ(order.kind(), tasks::InstructionKind::Kill);
            auto const expected{relation == TeamRelation::Hostile && !scripted
                                    ? carrier
                                    : EntityId{1, EntityType::Transport}};
            EXPECT_EQ(order.kill(), expected);
        }
    }
}

TEST(Economy, ScriptedKillObjectiveGetsTheOnlySquadBeforeEconomicDefence) {
    auto data{economic_scenario()};
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    place(data, Archetype::PowerNode, Team::Blue, {0., 40., 0.});
    place(data, Archetype::PointsFactory, Team::Blue, {});
    place(data, Archetype::Fighter, Team::Blue, {100., 0., 0.});
    place(data, Archetype::Fighter, Team::Red, {500., 0., 0.});
    auto const target{place(data, Archetype::Transport, Team::Red, {6500., 0., 0.}).id};
    data.logic.expressions = {data.logic.payloads.add(levels::EntityDestroyedExpr{target})};
    data.logic.rules = {{0, {data.logic.payloads.add(levels::WinEffect{Team::Blue})}}};

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    auto const& manager{simulation.task_manager()};
    auto const instructions{simulation.entity_tables()
                                .executors.const_view<EntityType::Fighter>()
                                .current_instructions};
    auto const order{manager.instruction(instructions[0])};
    ASSERT_EQ(order.kind(), tasks::InstructionKind::Kill);
    EXPECT_EQ(order.kill(), (EntityId{0, EntityType::Transport}));
    EXPECT_EQ(manager.economic_stats()[Team::Blue].guard_squads, 0u);
}

TEST(Economy, GuardChoosesThreatenedFactoryOverEquallyProductiveCoveredFactory) {
    auto data{economic_scenario()};
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    Vector3d const covered{-4500., 500., 500.};
    Vector3d const exposed{4500., 500., 500.};
    for (auto position : {covered, exposed}) {
        place(data, Archetype::PowerNode, Team::Blue, position + Vector3d{0., 40., 0.});
        place(data, Archetype::PointsFactory, Team::Blue, position);
    }
    place(data, Archetype::Fighter, Team::Blue, covered + Vector3d{250., 0., 0.});
    place(data, Archetype::Fighter, Team::Red, exposed + Vector3d{250., 0., 0.});

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    auto const& manager{simulation.task_manager()};
    EXPECT_EQ(manager.economic_stats()[Team::Blue].guard_squads, 1u);
    auto const& grid{manager.influence_grid()};
    auto const secure_cell{grid.cell_index(covered)};
    auto const exposed_cell{grid.cell_index(exposed)};
    ASSERT_TRUE(secure_cell);
    ASSERT_TRUE(exposed_cell);
    auto const committed{grid.field_values(tasks::InfluenceField::CommittedDefence, Team::Blue)};
    EXPECT_EQ(committed[*secure_cell], 0.f);
    EXPECT_GT(committed[*exposed_cell], 0.f);
    auto const instructions{simulation.entity_tables()
                                .executors.const_view<EntityType::Fighter>()
                                .current_instructions};
    auto const order{manager.instruction(instructions[0])};
    ASSERT_EQ(order.kind(), tasks::InstructionKind::Kill);
    EXPECT_EQ(order.kill(), (EntityId{1, EntityType::Fighter}));
}

TEST(Economy, SameCellCountsEachPoweredFactoryAndWorkingHaulerOnce) {
    auto data{economic_scenario()};
    data.runtime.economy.transport_speed = 1000.f;
    place(data, Archetype::PowerNode, Team::Blue, {240., 200., 30.});
    place(data, Archetype::PointsFactory, Team::Blue, {225., 200., 0.});
    place(data, Archetype::PointsFactory, Team::Blue, {255., 200., 0.});
    place(data, Archetype::PointsFactory, Team::Blue, {800., 200., 0.});
    place_resource(data, {200., 200., 0.}, ResourceBuildingMode::Producer, ResourceType::Pollen);
    place_resource(data, {277., 200., 0.}, ResourceBuildingMode::Consumer, ResourceType::Pollen);
    place(data, Archetype::Transport, Team::Blue, {200., 204., 0.});
    place(data, Archetype::Transport, Team::Blue, {200., 196., 0.});

    auto const guard_force{data.runtime.economy.building_guard_force};
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    auto const stats{simulation.task_manager().economic_stats()[Team::Blue]};
    EXPECT_EQ(stats.working_routes, 2u);
    // Each factory pays five points per second. Each hauler earns five in four ticks.
    EXPECT_NEAR(stats.points_per_minute, 2 * 300. + 2 * 750., .01);
    auto const& grid{simulation.task_manager().influence_grid()};
    auto const cell{grid.cell_index({240., 200., 30.})};
    ASSERT_TRUE(cell);
    auto const demand{grid.field_values(tasks::InfluenceField::DesiredFighterStrength, Team::Blue)};
    EXPECT_NEAR(demand[*cell], stats.points_per_minute / 60.f * guard_force, .01);
}
}
