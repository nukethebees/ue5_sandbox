#include "level_processing.h"

#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/team_array.h>

#include <algorithm>
#include <format>
#include <span>
#include <string_view>
#include <utility>

namespace ioj::levels::authoring {
namespace {
void assign_generated_entity_ids(std::span<EntitySpawnDefinition> entities) {
    FrameArray<std::string_view> explicit_ids;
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

auto detail::process_level(LevelInput input) -> LevelDefinition {
    LevelMetadata metadata{
        std::move(input.id), std::move(input.title), std::move(input.description), input.par_time};

    VirtualArray<LevelId> unlocks;
    for (auto& criterion : input.unlock) {
        unlocks.push_back(std::move(criterion.level_id));
    }

    assign_generated_entity_ids(input.entities);
    return LevelDefinition{std::move(metadata),
                           std::move(unlocks),
                           std::move(input.player),
                           std::move(input.camera),
                           std::move(input.logic),
                           std::move(input.entities),
                           std::move(input.mines),
                           std::move(input.minefields),
                           std::move(input.settings)};
}

}
