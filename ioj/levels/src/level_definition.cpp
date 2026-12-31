#include "validation.h"
#include <ioj/ascii.h>
#include <ioj/enum_array.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/levels/logic_validation.h>
#include <ioj/require.h>

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace ioj::levels {

auto LevelDefinition::entity(EntityId const& id) const -> EntitySpawnDefinition const& {
    auto const found{std::ranges::find(entities_, id, &EntitySpawnDefinition::id)};
    require(found != entities_.end(), "Unknown entity");
    return *found;
}

auto participating_team_count(LevelDefinition const& definition) -> std::size_t {
    EnumArray<bool, Team> present;
    for (auto const& entity : definition.entities()) {
        present[entity.team] = true;
    }
    return static_cast<std::size_t>(std::ranges::count(present, true));
}

auto LevelDefinition::make(LevelDefinitionComponents definition) -> LevelDefinition {
    require(!definition.metadata.id.empty(), "Level definition has no stable id");
    require(!blank(definition.metadata.title), "Level definition has no title");
    if (definition.metadata.par_time_seconds) {
        auto const par_time{*definition.metadata.par_time_seconds};
        require(std::isfinite(par_time) && par_time > 0.0f,
                "Level par time must be finite and greater than zero");
        require(!(definition.player_entity_id.empty()),
                "Level par time requires a player-controlled level");
    }
    auto const grid{detail::validate_collision_grid(definition.settings.collision_grid)};
    validate_minefield_radii(definition.minefields);

    auto const unlock_count{definition.unlock_level_ids.size()};
    for (std::uint32_t index{}; index < unlock_count; ++index) {
        auto const& id{definition.unlock_level_ids[index]};
        require(!id.empty(), "Level-completed unlock criterion has no level id");
        require(id != definition.metadata.id, "Level depends on itself");
        require(!std::ranges::contains(std::span{definition.unlock_level_ids}.first(index), id),
                "Duplicate unlock criterion");
    }

    auto const has_player{!definition.player_entity_id.empty()};
    auto const has_camera{definition.camera.has_value()};
    require(has_player != has_camera, "Level requires exactly one player or camera");

    auto const entity_ids{detail::validate_entities(definition)};
    if (definition.camera) {
        detail::validate_camera(*definition.camera, entity_ids);
    }

    validate_logic(definition.logic, definition.entities);
    return LevelDefinition{std::move(definition), grid};
}
} // namespace ioj::levels
