#include "level_processing.h"

#include <ioj/enum_array.h>
#include <ioj/expected.h>
#include <ioj/team_array.h>

#include <format>
#include <unordered_set>

namespace ioj::levels::authoring {
namespace {
void assign_generated_entity_ids(std::vector<EntitySpawnDefinition>& entities) {
    std::unordered_set<EntityId> used_ids;
    used_ids.reserve(entities.size());
    for (auto const& entity : entities) {
        if (!entity.id.empty()) {
            used_ids.insert(entity.id);
        }
    }

    TeamArray<EnumArray<std::size_t, EntityArchetype>> next_indices{};
    for (auto& entity : entities) {
        if (!entity.id.empty()) {
            continue;
        }

        auto& index{next_indices[entity.team][entity.archetype]};
        // Reserve explicit IDs before generating names, including IDs on later entities.
        do {
            entity.id =
                EntityId{std::format("{:s}-{:s}-{}", entity.team, entity.archetype, index++)};
        } while (!used_ids.insert(entity.id).second);
    }
}

}

auto detail::process_level(LevelInput input) -> LevelDefinitionReadResult {
    LevelDefinitionComponents result{
        .metadata = {std::move(input.id),
                     std::move(input.title),
                     std::move(input.description),
                     input.par_time},
        .player_entity_id = std::move(input.player),
        .camera = std::move(input.camera),
        .static_collision = std::move(input.static_collision),
        .settings = std::move(input.settings),
    };
    Diagnostics errors;
    if (input.unlock) {
        if (input.unlock->empty()) {
            errors.emplace_back(DiagnosticCode::MissingValue,
                                "level.unlock",
                                "Unlock requires at least one criterion");
        }
        for (auto& criterion : *input.unlock) {
            result.unlock_level_ids.push_back(std::move(criterion.level));
        }
    }
    result.logic = std::move(input.logic);
    result.entities.reserve(input.entities.size());
    for (auto& entity : input.entities) {
        result.entities.push_back({
            .id = std::move(entity.id),
            .archetype = entity.archetype,
            .team = entity.team,
            .position = entity.position,
            .rotation = {entity.rotation.x(), entity.rotation.y(), entity.rotation.z()},
            .spawn_time_seconds = entity.spawn_at,
            .overrides = {entity.health,
                          entity.laser_damage,
                          entity.initial_spawn_delay,
                          entity.spawn_cooldown,
                          entity.initial_fire_point},
        });
    }
    if (!errors.empty()) {
        return ioj::err<LevelDefinitionReadResult>(std::move(errors));
    }
    assign_generated_entity_ids(result.entities);
    return LevelDefinition::make(std::move(result));
}

}
