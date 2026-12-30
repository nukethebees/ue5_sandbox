#include "validation.h"
#include <ioj/ascii.h>
#include <ioj/enum_array.h>
#include <ioj/expected.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/levels/logic_validation.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <format>
#include <span>
#include <utility>

namespace ioj::levels {

auto LevelDefinition::entity(EntityId const& id) const -> EntitySpawnDefinition const& {
    auto const found{std::ranges::find(entities_, id, &EntitySpawnDefinition::id)};
    assert(found != entities_.end());
    return *found;
}

auto participating_team_count(LevelDefinition const& definition) -> std::size_t {
    EnumArray<bool, Team> present;
    for (auto const& entity : definition.entities()) {
        present[entity.team] = true;
    }
    return static_cast<std::size_t>(std::ranges::count(present, true));
}

auto LevelDefinition::make(LevelDefinitionComponents definition)
    -> std::expected<LevelDefinition, Diagnostics> {
    Diagnostics result;
    if (definition.metadata.id.empty()) {
        result.add(DiagnosticCode::MissingLevelId, "level.id", "Level definition has no stable id");
    }
    if (blank(definition.metadata.title)) {
        result.add(DiagnosticCode::MissingTitle, "level.title", "Level definition has no title");
    }
    if (definition.metadata.par_time_seconds) {
        auto const par_time{*definition.metadata.par_time_seconds};
        if (!std::isfinite(par_time) || par_time <= 0.0f) {
            result.add(DiagnosticCode::InvalidParTime,
                       "level.par-time",
                       "Level par time must be finite and greater than zero");
        }
        if (definition.player_entity_id.empty()) {
            result.add(DiagnosticCode::UnexpectedParTime,
                       "level.par-time",
                       "Level par time requires a player-controlled level");
        }
    }
    auto const grid{detail::validate_collision_grid(definition.settings.collision_grid, result)};
    validate_minefield_radii(definition.minefields, "level.minefields", result);

    auto const unlock_count{definition.unlock_level_ids.size()};
    for (std::uint32_t index{}; index < unlock_count; ++index) {
        auto const& id{definition.unlock_level_ids[index]};
        if (id.empty()) {
            result.add(DiagnosticCode::MissingUnlockLevelId,
                       "level.unlock",
                       "Level-completed unlock criterion has no level id");
            continue;
        }
        if (id == definition.metadata.id) {
            result.add(DiagnosticCode::SelfUnlockDependency,
                       "level.unlock",
                       std::format("Level '{}' requires itself to be completed", id.value));
        }
        if (std::ranges::contains(std::span{definition.unlock_level_ids}.first(index), id)) {
            result.add(DiagnosticCode::DuplicateUnlockCriterion,
                       "level.unlock",
                       std::format("Level-completed criterion for '{}' is duplicated", id.value));
        }
    }

    auto const has_player{!definition.player_entity_id.empty()};
    auto const has_camera{definition.camera.has_value()};
    if (!has_player && !has_camera) {
        result.add(DiagnosticCode::MissingViewpoint,
                   "level",
                   "Level definition has neither a player nor an initial camera");
    } else if (has_player && has_camera) {
        result.add(DiagnosticCode::ConflictingViewpoints,
                   "level",
                   "Level definition cannot have both a player and an initial camera");
    }

    auto const entity_ids{detail::validate_entities(definition, result)};
    if (definition.camera) {
        detail::validate_camera(*definition.camera, entity_ids, result);
    }

    validate_logic(definition.logic, definition.entities, result);
    if (!result.errors.empty()) {
        return ioj::err<std::expected<LevelDefinition, Diagnostics>>(std::move(result));
    }
    return LevelDefinition{std::move(definition), *grid};
}
} // namespace ioj::levels
