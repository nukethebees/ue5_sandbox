#include "simulation_fixture.h"
#include <ioj/levels/level_definition.h>
#include <ioj/sim/levels/level_compilation.h>

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>

namespace ioj::sim::tests {
auto SimulationScenario::compile() && -> LevelSimInitData {
    if (entities.empty()) {
        assert(logic == levels::LogicDefinition{});
        return std::move(runtime);
    }

    levels::EntityId player_id{};
    std::optional<levels::LevelCameraDefinition> camera;
    auto const player{std::ranges::find(entities,
                                        levels::EntityArchetype::PlayerFighter,
                                        &levels::EntitySpawnDefinition::archetype)};
    if (player != entities.end()) {
        player_id = player->id;
    } else {
        camera = levels::LevelCameraDefinition{
            .offset_direction = {-1., 0., 0.},
            .distance = 1000.,
        };
        if (entities[0].id.empty()) {
            entities[0].id = levels::EntityId{strings.intern("camera-target")};
        }
        camera->target_entity_ids.push_back(entities[0].id);
    }

    levels::LevelDefinition definition{levels::LevelId{"test-scenario"},
                                       {},
                                       std::move(player_id),
                                       std::move(camera),
                                       std::move(logic),
                                       std::move(entities),
                                       {},
                                       {},
                                       {}};
    levels::compile_level(definition, runtime);
    return std::move(runtime);
}
}
