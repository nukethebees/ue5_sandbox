#include "worldless_simulation_test.h"

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <algorithm>
namespace ioj::sim::tests {
WorldlessSimulationTest::WorldlessSimulationTest(LevelSimInitData data)
    : simulation_{std::move(data), *std::pmr::new_delete_resource()} {}

auto WorldlessSimulationTest::advance(time_type const dt) -> bool {
    auto const previous_tick{simulation_.clock().get_completed_ticks()};
    simulation_.advance(dt);
    return simulation_.clock().get_completed_ticks() != previous_tick;
}

void WorldlessSimulationTest::queue_damage(std::span<EntityId const> const targets,
                                           std::int32_t const damage,
                                           EntityId const instigator) {
    auto& events{LevelSimTestAccess::damage_queue(simulation_)};
    for (auto const target : targets) {
        events.add(target, damage, instigator);
    }
}
void WorldlessSimulationTest::queue_kills(std::span<EntityId const> const targets,
                                          EntityId const instigator) {
    auto& events{LevelSimTestAccess::damage_queue(simulation_)};
    for (auto const target : targets) {
        auto const state{observe_entity(simulation_, target)};
        assert(state);
        events.add(target, std::max(1, state->health.value()), instigator);
    }
}

}
#include <memory_resource>

namespace ioj::sim::tests {
auto make_simulation_data(SimulationFixture const& fixture) -> LevelSimInitData {
    LevelSimInitData data;
    data.clock_settings = fixture.data.clock_settings;
    data.lasers = fixture.data.lasers;
    data.collision.overlap_response = fixture.data.collision.overlap_response;
    data.capital_ships = fixture.data.capital_ships;
    data.fighters = fixture.data.fighters;
    data.turrets = fixture.data.turrets;
    data.spinners = fixture.data.spinners;
    data.collision.entity_bounds = fixture.data.collision.entity_bounds;
    data.collision.grid_spec = fixture.data.collision.grid_spec;
    data.tick_memory_capacity_bytes = fixture.data.tick_memory_capacity_bytes;
    data.phase_memory_capacity_bytes = fixture.data.phase_memory_capacity_bytes;
    return data;
}
auto make_player_spawn(SimulationFixture const& fixture, Transform3d transform)
    -> player::PlayerSpawnData {
    auto player{fixture.player};
    player.transform = transform;
    return player;
}
auto SimulationScenario::compile() && -> LevelSimInitData {
    if (entities.empty()) {
        assert(logic == levels::LogicDefinition{});
        return std::move(runtime);
    }

    levels::LevelDefinitionComponents authored{
        .metadata = {.id = levels::LevelId{"test-scenario"}, .title = "Test scenario"},
        .logic = std::move(logic),
        .entities = std::move(entities),
        .relationships = runtime.relationships,
    };
    auto const player{std::ranges::find(authored.entities,
                                        levels::EntityArchetype::PlayerFighter,
                                        &levels::EntitySpawnDefinition::archetype)};
    if (player != authored.entities.end()) {
        authored.player_entity_id = player->id;
    } else {
        authored.camera = levels::LevelCameraDefinition{
            .target_entity_ids = {authored.entities.front().id},
            .offset_direction = {-1., 0., 0.},
            .distance = 1000.,
        };
    }

    auto definition{levels::LevelDefinition::make(std::move(authored))};
    assert(definition);
    auto compiled{levels::compile_level(*definition, runtime)};
    assert(compiled);
    return std::move(runtime);
}

auto add_player_spawn(SimulationScenario& data, player::PlayerSpawnData spawn) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(data.entities.size())};
    data.entities.push_back({
        .id = levels::EntityId{"entity-" + std::to_string(index)},
        .archetype = levels::EntityArchetype::PlayerFighter,
        .team = spawn.team,
        .position = spawn.transform.location,
        .rotation = spawn.transform.rotator(),
    });
    data.runtime.player.emplace(spawn);
    return index;
}
auto add_capital_spawn(SimulationScenario& data,
                       Vector3f location,
                       Team team,
                       float initial_spawn_delay,
                       float spawn_cooldown,
                       std::optional<settings::PositiveHealth> health) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(data.entities.size())};
    data.entities.push_back({
        .id = levels::EntityId{"entity-" + std::to_string(index)},
        .archetype = levels::EntityArchetype::CapitalShip,
        .team = team,
        .position = Vector3d{location},
        .health = health,
        .initial_spawn_delay = NonNegativeFinite<float>::make(initial_spawn_delay),
        .spawn_cooldown = NonNegativeFinite<float>::make(spawn_cooldown),
    });
    return index;
}
auto add_turret_spawn(SimulationScenario& data,
                      Vector3f location,
                      Rotator3f rotation,
                      Team team,
                      std::optional<settings::PositiveHealth> health,
                      std::optional<NonNegative<std::int32_t>> laser_damage) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(data.entities.size())};
    data.entities.push_back({
        .id = levels::EntityId{"entity-" + std::to_string(index)},
        .archetype = levels::EntityArchetype::StaticTurret,
        .team = team,
        .position = Vector3d{location},
        .rotation = {rotation.pitch, rotation.yaw, rotation.roll},
        .health = health,
        .laser_damage = laser_damage,
    });
    return index;
}
void
    add_test_generator(SimulationScenario& data, Vector3f location, Team team, float supply_range) {
    data.entities.push_back({
        .id = levels::EntityId{"generator-" + std::to_string(data.entities.size())},
        .archetype = levels::EntityArchetype::PowerNode,
        .team = team,
        .position = Vector3d{location},
        .supply_range = NonNegativeFinite<float>::make(supply_range),
    });
}
auto add_spinner_spawn(SimulationScenario& data,
                       Vector3f location,
                       float const yaw,
                       std::int32_t const initial_fire_point_index) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(data.entities.size())};
    data.entities.push_back({
        .id = levels::EntityId{"entity-" + std::to_string(index)},
        .archetype = levels::EntityArchetype::TubeSpinner,
        .team = Team::White,
        .position = Vector3d{location},
        .rotation = {0., yaw, 0.},
        .initial_fire_point = NonNegative<std::int32_t>::make(initial_fire_point_index),
    });
    return index;
}
}
