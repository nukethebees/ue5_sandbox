#include "level_processing.h"

#include <ioj/enum_array.h>
#include <ioj/expected.h>
#include <ioj/team_array.h>

#include <algorithm>
#include <format>
#include <string_view>
#include <utility>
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
        .logic = std::move(input.logic),
        .entities = std::move(input.entities),
        .static_collision = std::move(input.static_collision),
        .settings = std::move(input.settings),
    };
    if (input.unlock) {
        if (input.unlock->empty()) {
            Diagnostics errors;
            errors.emplace_back(DiagnosticCode::MissingValue,
                                "level.unlock",
                                "Unlock requires at least one criterion");
            return ioj::err<LevelDefinitionReadResult>(std::move(errors));
        }
        for (auto& criterion : *input.unlock) {
            result.unlock_level_ids.push_back(std::move(criterion.level));
        }
    }

    assign_generated_entity_ids(result.entities);
    return LevelDefinition::make(std::move(result));
}

}
