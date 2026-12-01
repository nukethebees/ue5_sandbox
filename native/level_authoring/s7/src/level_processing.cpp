#include "level_processing.h"

#include <ioj/enum_array.h>
#include <ioj/expected.h>
#include <ioj/team_array.h>

#include <algorithm>
#include <format>
#include <string_view>
#include <vector>

namespace ioj::levels::authoring {
namespace {
void assign_generated_entity_ids(std::vector<EntitySpawnDefinition>& entities) {
    std::vector<std::string_view> explicit_ids;
    for (auto const& entity : entities) {
        if (!entity.id.empty()) {
            explicit_ids.push_back(entity.id.value);
        }
    }
    if (explicit_ids.size() == entities.size()) {
        return;
    }
    std::ranges::sort(explicit_ids);

    TeamArray<EnumArray<std::size_t, EntityArchetype>> next_indices{};
    for (auto& entity : entities) {
        if (!entity.id.empty()) {
            continue;
        }

        auto& index{next_indices[entity.team][entity.archetype]};
        // Each team/archetype counter produces unique names. Only authored IDs can collide.
        do {
            entity.id =
                EntityId{std::format("{:s}-{:s}-{}", entity.team, entity.archetype, index++)};
        } while (std::ranges::binary_search(explicit_ids, entity.id.value));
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
