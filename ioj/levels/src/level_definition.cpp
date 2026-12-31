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

LevelDefinition::LevelDefinition(LevelMetadata metadata,
                                 VirtualArray<LevelId> unlock_level_ids,
                                 EntityId player_entity_id,
                                 std::optional<LevelCameraDefinition> camera,
                                 LogicDefinition logic,
                                 VirtualArray<EntitySpawnDefinition> entities,
                                 VirtualArray<MinePlacement> mines,
                                 VirtualArray<Minefield> minefields,
                                 settings::Settings settings)
    : metadata_{std::move(metadata)}
    , unlock_level_ids_{std::move(unlock_level_ids)}
    , player_entity_id_{std::move(player_entity_id)}
    , camera_{std::move(camera)}
    , logic_{std::move(logic)}
    , entities_{std::move(entities)}
    , mines_{std::move(mines)}
    , minefields_{std::move(minefields)}
    , settings_{std::move(settings)}
    , grid_spec_{detail::validate_collision_grid(settings_.collision_grid)} {
    require(!metadata_.id.empty(), "Level definition has no stable id");
    require(!blank(metadata_.title), "Level definition has no title");
    if (metadata_.par_time_seconds) {
        auto const par_time{*metadata_.par_time_seconds};
        require(std::isfinite(par_time) && par_time > 0.0f,
                "Level par time must be finite and greater than zero");
        require(!player_entity_id_.empty(), "Level par time requires a player-controlled level");
    }
    validate_minefield_radii(minefields_);

    auto const unlock_count{unlock_level_ids_.size()};
    for (std::uint32_t index{}; index < unlock_count; ++index) {
        auto const& id{unlock_level_ids_[index]};
        require(!id.empty(), "Level-completed unlock criterion has no level id");
        require(id != metadata_.id, "Level depends on itself");
        require(!std::ranges::contains(std::span{unlock_level_ids_}.first(index), id),
                "Duplicate unlock criterion");
    }

    auto const has_player{!player_entity_id_.empty()};
    auto const has_camera{camera_.has_value()};
    require(has_player != has_camera, "Level requires exactly one player or camera");

    auto const entity_ids{detail::validate_entities(entities_, player_entity_id_)};
    if (camera_) {
        detail::validate_camera(*camera_, entity_ids);
    }

    validate_logic(logic_, entities_);
}
} // namespace ioj::levels
