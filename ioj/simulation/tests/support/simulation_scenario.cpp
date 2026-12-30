#include "simulation_fixture.h"
#include <ioj/sim/levels/level_compilation.h>

#include <algorithm>
#include <cassert>
#include <memory_resource>
#include <utility>

namespace ioj::sim::tests {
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
            .offset_direction = {-1., 0., 0.},
            .distance = 1000.,
        };
        authored.camera->target_entity_ids.push_back(authored.entities[0].id);
    }

    auto definition{levels::LevelDefinition::make(std::move(authored))};
    assert(definition);
    auto compiled{levels::compile_level(*definition, runtime, *std::pmr::get_default_resource())};
    assert(compiled);
    return std::move(runtime);
}
}
