#include "../support/simulation_test_support.h"
#include "../support/visible_beams.h"
#include <ioj/column_math.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/collision/world_aabbs.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/levels/simulation_settings.h>
#include <ioj/sim/testing/level_sim_test_access.h>
#include <ioj/sim/turrets/sim.h>
#include <ioj/sim/turrets/turret_weapon.h>

#include <memory_resource>

namespace ioj::sim {
namespace {
void power_turret_duel(tests::SimulationScenario& data) {
    data.runtime.economy.link_damage_per_tick = 0;
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    data.runtime.economy.generator_connection_range = 500000.f;
    tests::add_test_generator(data, {0.f, -400000.f, 0.f}, Team::Blue);
    tests::add_test_generator(data, {0.f, 400000.f, 0.f}, Team::Red);
}

void add_worldless_turrets(tests::SimulationScenario& data,
                           std::span<Vector3f const> const locations,
                           std::span<Team const> const teams,
                           std::int32_t const laser_damage) {
    assert(static_cast<std::int32_t>(locations.size()) == static_cast<std::int32_t>(teams.size()));
    auto const count{static_cast<std::int32_t>(locations.size())};
    for (std::int32_t i{}; i < count; ++i) {
        tests::add_turret_spawn(data,
                                locations[i],
                                {},
                                teams[i],
                                {},
                                ioj::NonNegative<std::int32_t>::make(laser_damage));
    }
    power_turret_duel(data);
}

void check_beam_damage(int tick_rate, float damage_per_second) {
    SCOPED_TRACE(::testing::Message{} << damage_per_second << " DPS at " << tick_rate << " Hz");
    tests::SimulationScenario data{tests::make_simulation_data(tests::make_fixture())};
    data.runtime.clock_settings.tick_rate = Frequency::make(tick_rate);
    data.runtime.turrets.fire_point_offset = {};
    for (auto const x : {0.f, 8000.f, -8000.f}) {
        tests::add_turret_spawn(data,
                                {x, 0.f, 0.f},
                                {},
                                x == 0.f ? Team::Blue : Team::Red,
                                settings::PositiveHealth{Health{200}});
        auto& turret{data.entities.back()};
        turret.weapon = TurretWeapon::Beam;
        turret.beam = levels::BeamWeaponOverrides{
            .damage_per_second = NonNegativeFinite<float>::make(damage_per_second),
            .max_distance = NonNegativeFinite<float>::make(x == 0.f ? 10000.f : 0.f),
        };
    }
    power_turret_duel(data);

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    auto const& turrets{simulation.turrets()};
    auto const ids{turrets.get_entities().entity_ids()};
    auto const& health{simulation.entity_tables().health};
    int hits{};
    for (int tick{}; tick < tick_rate * 4 && hits < tick_rate * 2; ++tick) {
        simulation.advance(dt);
        auto const segments{tests::visible_beams(simulation, beams::BeamStyle::Attack)};
        if (segments.empty()) {
            continue;
        }

        ASSERT_EQ(segments.size(), 1u);
        ++hits;
        auto const damage{
            static_cast<int>(hits * static_cast<double>(damage_per_second) / tick_rate)};
        EXPECT_EQ(health.health(ids[1]).value() + health.health(ids[2]).value(), 400 - damage);
        if (hits == 3) {
            // Interrupt fractional contact and force the emitter to acquire the other target.
            collision::WorldAABBs blockers;
            blockers.add({-4100.f, -2000.f, -2000.f}, {-3900.f, 2000.f, 2000.f});
            blockers.add({3900.f, -2000.f, -2000.f}, {4100.f, 2000.f, 2000.f});
            auto const old_target_x{segments.front().end.x()};
            auto& spatial{LevelSimTestAccess::spatial_queries(simulation)};
            spatial.set_static_collision(std::move(blockers));
            for (int blocked{}; blocked < tick_rate; ++blocked) {
                simulation.advance(dt);
                EXPECT_TRUE(tests::visible_beams(simulation, beams::BeamStyle::Attack).empty());
            }

            collision::WorldAABBs remaining;
            auto const wall_x{old_target_x * 0.5f};
            remaining.add({wall_x - 100.f, -2000.f, -2000.f}, {wall_x + 100.f, 2000.f, 2000.f});
            spatial.set_static_collision(std::move(remaining));
        }
    }
    EXPECT_EQ(hits, tick_rate * 2);
}
}

auto make_turret_duel(std::int32_t const laser_damage) -> LevelSimInitData {
    tests::SimulationScenario data{tests::make_simulation_data(tests::make_fixture())};
    auto const damage{NonNegative<std::int32_t>::make(laser_damage)};
    tests::add_turret_spawn(data,
                            {190.f, -3200.f, 40.f},
                            {},
                            Team::Blue,
                            settings::PositiveHealth{Health{100000}},
                            damage);
    tests::add_turret_spawn(data, {190.f, 2280.f, 40.f}, {}, Team::Red, {}, damage);
    power_turret_duel(data);
    return std::move(data).compile();
}

TEST(WorldlessSpaceGameSimulation, PitchedProjectileAndBeamTurretsRotateTheAuthoredMuzzleAtSpawn) {
    settings::Settings settings{};
    settings.entity_definitions.turret.fire_point = {40.f, 20.f, 150.f};
    tests::SimulationScenario data;
    apply_settings(settings, data.runtime);
    tests::add_turret_spawn(data, {1000.f, 2000.f, 3000.f}, {90.f, 0.f, 0.f}, Team::Blue);
    data.entities.back().weapon = TurretWeapon::Projectile;
    tests::add_turret_spawn(data, {1000.f, -2000.f, 3000.f}, {90.f, 0.f, 0.f}, Team::Blue);
    data.entities.back().weapon = TurretWeapon::Beam;

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    auto const turrets{simulation.turrets().get_entities()};
    ASSERT_EQ(turrets.num(), 2u);
    EXPECT_EQ(turrets.weapons()[0], TurretWeapon::Projectile);
    EXPECT_EQ(turrets.weapons()[1], TurretWeapon::Beam);
    auto const muzzles{turrets.view_fire_point_locations().resolve()};
    EXPECT_LT(size(vector_at(muzzles, 0) - Vector3f{850.f, 2020.f, 3040.f}), .001f);
    EXPECT_LT(size(vector_at(muzzles, 1) - Vector3f{850.f, -1980.f, 3040.f}), .001f);
}

TEST(WorldlessSpaceGameSimulation, BeamTurretHeatsOnFractionalHitsAndWaitsForFullCooldown) {
    tests::SimulationScenario data{tests::make_simulation_data(tests::make_fixture())};
    data.runtime.clock_settings.tick_rate = Frequency::make(8);
    data.runtime.turrets.fire_point_offset = {};
    data.runtime.turrets.beam_burst_seconds = PositiveFinite<float>{0.375f};
    data.runtime.turrets.beam_cooldown_seconds = PositiveFinite<float>{0.25f};
    for (auto const team : {Team::Blue, Team::Red}) {
        auto const emitter{team == Team::Blue};
        tests::add_turret_spawn(data,
                                {emitter ? 0.f : 8000.f, 0.f, 0.f},
                                {},
                                team,
                                settings::PositiveHealth{Health{200}});
        data.entities.back().weapon = TurretWeapon::Beam;
        data.entities.back().beam = levels::BeamWeaponOverrides{
            .damage_per_second = NonNegativeFinite<float>::make(2.f),
            .max_distance = NonNegativeFinite<float>::make(emitter ? 10000.f : 0.f),
        };
    }
    power_turret_duel(data);

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    auto const contacts = [&] {
        return tests::visible_beams(simulation, beams::BeamStyle::Attack);
    };
    for (int tick{}; tick < 16 && contacts().empty(); ++tick) {
        simulation.advance(dt);
    }
    ASSERT_EQ(contacts().size(), 1u);

    auto const target{simulation.turrets().get_entities().entity_ids()[1]};
    for (int tick{}; tick < 2; ++tick) {
        simulation.advance(dt);
        ASSERT_EQ(contacts().size(), 1u);
    }
    EXPECT_EQ(simulation.entity_tables().health.health(target), Health{200});
    for (int tick{}; tick < 2; ++tick) {
        simulation.advance(dt);
        EXPECT_TRUE(contacts().empty());
    }
    simulation.advance(dt);
    EXPECT_EQ(contacts().size(), 1u);
    EXPECT_EQ(simulation.entity_tables().health.health(target), Health{199});
}

TEST(WorldlessSpaceGameSimulation, TurretsLineOfSightBlocking) {
    auto const config{tests::make_fixture()};
    tests::SimulationScenario data{tests::make_simulation_data(config)};
    std::vector<Vector3f> const locations{{{-5000.f, 0.f, 0.f}}, {{5000.f, 0.f, 0.f}}};
    std::vector<Team> const teams{Team::Blue, Team::Red};
    add_worldless_turrets(data, locations, teams, 0);
    tests::WorldlessSimulationTest harness{std::move(data).compile()};

    auto& simulation{harness.simulation()};
    simulation.start();
    simulation.advance(2.0);
    auto const spawn_count_before_blocker{simulation.lasers().get_number_spawned()};
    collision::WorldAABBs blockers;
    blockers.add({{-500.f, -3000.f, -3000.f}}, {{500.f, 3000.f, 3000.f}});
    LevelSimTestAccess::spatial_queries(simulation).set_static_collision(std::move(blockers));
    simulation.advance(2.0);
    EXPECT_GT(spawn_count_before_blocker, 0) << "Turrets fire before blocking";
    EXPECT_EQ(spawn_count_before_blocker, harness.simulation().lasers().get_number_spawned())
        << "Turrets stop firing after line of sight is blocked";
}

TEST(WorldlessSpaceGameSimulation, TurretsSearchRequiresLineOfSight) {
    auto const config{tests::make_fixture()};
    tests::SimulationScenario data{tests::make_simulation_data(config)};
    // Both sight lines clear the firing turret's hull before reaching the central wall.
    std::vector<Vector3f> const locations{
        {{-5000.f, 0.f, 0.f}}, {{5000.f, 0.f, 0.f}}, {{5000.f, 1000.f, 0.f}}};
    std::vector<Team> const teams{Team::Blue, Team::Red, Team::Red};
    add_worldless_turrets(data, locations, teams, 0);
    data.runtime.collision.static_bounds.add({{-100.f, -300.f, -3000.f}}, {{100.f, 300.f, 3000.f}});
    tests::WorldlessSimulationTest harness{std::move(data).compile()};

    harness.simulation().start();
    harness.simulation().advance(1.0);
    auto const turrets{harness.simulation().turrets().get_entities()};
    ASSERT_EQ(turrets.num(), 3u);
    EXPECT_EQ(turrets.target_ids()[0], turrets.entity_ids()[2])
        << "Blue turret selects the red turret visible past the wall";
}

TEST(WorldlessSpaceGameSimulation, TurretsKillEnemy) {
    LevelSim simulation{make_turret_duel(100), *std::pmr::new_delete_resource()};
    simulation.start();
    simulation.advance(3.0);

    auto const survivors{simulation.turrets().get_entities()};
    ASSERT_EQ(survivors.num(), 1);
    EXPECT_EQ(survivors.teams()[0], Team::Blue);
    EXPECT_EQ(simulation.entity_ledger().count_kills(Team::Blue), 1);
    EXPECT_FALSE(survivors.target_ids()[0].is_valid());

    check_beam_damage(30, 7.5f);
    check_beam_damage(60, 7.5f);
    check_beam_damage(30, 1.f);
    check_beam_damage(60, 60.f);
}

TEST(WorldlessSpaceGameSimulation, TurretsZeroDamage) {
    auto data{make_turret_duel(0)};
    data.clock_settings.tick_rate = Frequency::make(60.0);
    data.turrets.laser.rounds_per_minute = PositiveFinite<float>{14400.f};
    LevelSim simulation{std::move(data), *std::pmr::new_delete_resource()};
    auto const& turrets{simulation.turrets()};
    auto const ids{turrets.get_entities().entity_ids()};
    auto const blue{ids[0]};
    auto const red{ids[1]};
    auto const blue_health{
        simulation.entity_tables().health.const_view<EntityType::Turret>().health(blue)};
    auto const red_health{
        simulation.entity_tables().health.const_view<EntityType::Turret>().health(red)};
    simulation.start();
    simulation.advance(3.0);
    auto const previous_shots{simulation.lasers().get_number_spawned()};
    simulation.advance(simulation.clock().tick_period());
    EXPECT_EQ(simulation.lasers().get_number_spawned(), previous_shots + 8u);

    ASSERT_EQ(turrets.num_instances(), 2);
    EXPECT_EQ(simulation.entity_tables().health.const_view<EntityType::Turret>().health(blue),
              blue_health);
    EXPECT_EQ(simulation.entity_tables().health.const_view<EntityType::Turret>().health(red),
              red_health);

    check_beam_damage(60, 0.f);
}

}
