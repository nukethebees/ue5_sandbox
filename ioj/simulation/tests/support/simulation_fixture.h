#pragma once
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/logic_definition.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

namespace ioj::sim::tests {
struct SimulationFixture {
    LevelSimInitData data;
    player::PlayerSpawnData player;
};

struct SimulationScenario {
    explicit SimulationScenario(LevelSimInitData data = {})
        : runtime{std::move(data)} {}
    auto compile() && -> LevelSimInitData;

    LevelSimInitData runtime;
    Strings strings;
    VirtualArray<levels::EntitySpawnDefinition> entities;
    levels::LogicDefinition logic;
};
auto make_fixture() -> SimulationFixture;
auto make_simulation_data(SimulationFixture const& fixture) -> LevelSimInitData;
auto make_player_spawn(SimulationFixture const& fixture, RigidTransform3f transform = {})
    -> player::PlayerSpawnData;
auto add_player_spawn(SimulationScenario& data, player::PlayerSpawnData spawn) -> std::uint32_t;
auto add_capital_spawn(SimulationScenario& data,
                       Vector3f location,
                       Team team,
                       float initial_spawn_delay = 0.f,
                       float spawn_cooldown = 60.f,
                       std::optional<settings::PositiveHealth> health = {}) -> std::uint32_t;
auto add_turret_spawn(SimulationScenario& data,
                      Vector3f location,
                      Rotator3f rotation,
                      Team team,
                      std::optional<settings::PositiveHealth> health = {},
                      std::optional<NonNegative<std::int32_t>> laser_damage = {}) -> std::uint32_t;

}
