#include "validation.h"
#include <ioj/enum_array.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/levels/logic_validation.h>
#include <ioj/require.h>

#include <algorithm>
#include <utility>

namespace ioj::levels {

auto LevelDefinition::entity(EntityId const& id) const -> EntitySpawnDefinition const& {
    require(!id.empty(), "Unknown entity");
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

LevelDefinition::LevelDefinition(LevelId level_id,
                                 EntityId player_entity_id,
                                 std::optional<LevelCameraDefinition> camera,
                                 LogicDefinition logic,
                                 VirtualArray<EntitySpawnDefinition> entities,
                                 VirtualArray<MinePlacement> mines,
                                 VirtualArray<Minefield> minefields,
                                 settings::Settings settings)
    : id_{std::move(level_id)}
    , player_entity_id_{std::move(player_entity_id)}
    , camera_{std::move(camera)}
    , logic_{std::move(logic)}
    , entities_{std::move(entities)}
    , mines_{std::move(mines)}
    , minefields_{std::move(minefields)}
    , settings_{std::move(settings)}
    , grid_spec_{detail::validate_collision_grid(settings_.collision_grid)} {
    require(!id_.empty(), "Level definition has no stable id");
    validate_minefield_radii(minefields_);

    auto const has_player{!player_entity_id_.empty()};
    auto const has_camera{camera_.has_value()};
    require(has_player != has_camera, "Level requires exactly one player or camera");

    detail::IdSet entity_ids;
    detail::validate_entities(entities_, player_entity_id_, entity_ids);
    if (camera_) {
        detail::validate_camera(*camera_, entity_ids);
    }

    validate_logic(logic_, entities_);
}
} // namespace ioj::levels
