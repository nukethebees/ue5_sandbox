#include "worldless_simulation_test.h"

#include <ioj/sim/levels/level_compilation.h>

#include <algorithm>
#include <memory_resource>
#include <optional>

namespace ioj::sim::tests {
WorldlessSimulationTest::WorldlessSimulationTest(LevelSimInitData data)
    : simulation_{[&data] {
        std::optional<LevelResult> tick_zero_result;
        return LevelSim{std::move(data), *std::pmr::new_delete_resource(), tick_zero_result};
    }()} {}

auto WorldlessSimulationTest::advance(time_type const dt) -> bool {
    auto const previous_tick{simulation_.clock().get_completed_ticks()};
    simulation_.advance(dt);
    return simulation_.clock().get_completed_ticks() != previous_tick;
}
auto make_simulation_data(SimulationFixture const& fixture) -> LevelSimInitData {
    LevelSimInitData data;
    data.clock_settings = fixture.data.clock_settings;
    data.lasers = fixture.data.lasers;
    data.collision.overlap_response = fixture.data.collision.overlap_response;
    data.capital_ships = fixture.data.capital_ships;
    data.fighter_launch_points = fixture.data.fighter_launch_points;
    data.column_launch_count = fixture.data.column_launch_count;
    data.fighters = fixture.data.fighters;
    data.fighter_fire_point_distance = fixture.data.fighter_fire_point_distance;
    data.turrets = fixture.data.turrets;
    data.turret_fire_point_offset = fixture.data.turret_fire_point_offset;
    data.collision.entity_bounds = fixture.data.collision.entity_bounds;
    data.collision.grid_spec = fixture.data.collision.grid_spec;
    data.tick_memory_capacity_bytes = fixture.data.tick_memory_capacity_bytes;
    data.phase_memory_capacity_bytes = fixture.data.phase_memory_capacity_bytes;
    return data;
}
auto make_player_spawn(SimulationFixture const& fixture, Transform3f transform)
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
        .position = Vector3f{location},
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
        .position = Vector3f{location},
        .rotation = {rotation.pitch, rotation.yaw, rotation.roll},
        .health = health,
        .laser_damage = laser_damage,
    });
    return index;
}
}
