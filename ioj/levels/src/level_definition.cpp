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
        result.emplace_back(
            DiagnosticCode::MissingLevelId, "level.id", "Level definition has no stable id");
    }
    if (blank(definition.metadata.title)) {
        result.emplace_back(
            DiagnosticCode::MissingTitle, "level.title", "Level definition has no title");
    }
    if (definition.metadata.par_time_seconds) {
        auto const par_time{*definition.metadata.par_time_seconds};
        if (!std::isfinite(par_time) || par_time <= 0.0f) {
            result.emplace_back(DiagnosticCode::InvalidParTime,
                                "level.par-time",
                                "Level par time must be finite and greater than zero");
        }
        if (definition.player_entity_id.empty()) {
            result.emplace_back(DiagnosticCode::UnexpectedParTime,
                                "level.par-time",
                                "Level par time requires a player-controlled level");
        }
    }
    auto const grid{detail::validate_collision_grid(definition.settings.collision_grid, result)};
    validate_minefield_radii(definition.minefields, "level.minefields", result);

    auto const unlock_count{definition.unlock_level_ids.size()};
    for (std::size_t index{}; index < unlock_count; ++index) {
        auto const& id{definition.unlock_level_ids[index]};
        if (id.empty()) {
            result.emplace_back(DiagnosticCode::MissingUnlockLevelId,
                                "level.unlock",
                                "Level-completed unlock criterion has no level id");
            continue;
        }
        if (id == definition.metadata.id) {
            result.emplace_back(
                DiagnosticCode::SelfUnlockDependency,
                "level.unlock",
                std::format("Level '{}' requires itself to be completed", id.value));
        }
        if (std::ranges::contains(std::span{definition.unlock_level_ids}.first(index), id)) {
            result.emplace_back(
                DiagnosticCode::DuplicateUnlockCriterion,
                "level.unlock",
                std::format("Level-completed criterion for '{}' is duplicated", id.value));
        }
    }

    auto const has_player{!definition.player_entity_id.empty()};
    auto const has_camera{definition.camera.has_value()};
    if (!has_player && !has_camera) {
        result.emplace_back(DiagnosticCode::MissingViewpoint,
                            "level",
                            "Level definition has neither a player nor an initial camera");
    } else if (has_player && has_camera) {
        result.emplace_back(DiagnosticCode::ConflictingViewpoints,
                            "level",
                            "Level definition cannot have both a player and an initial camera");
    }

    auto const entity_ids{detail::validate_entities(definition, result)};
    if (definition.camera) {
        detail::validate_camera(*definition.camera, entity_ids, result);
    }
    auto logic_errors{validate_logic(definition.logic, definition.entities)};
    result.insert(result.end(),
                  std::make_move_iterator(logic_errors.begin()),
                  std::make_move_iterator(logic_errors.end()));
    if (!result.empty()) {
        return ioj::err<std::expected<LevelDefinition, Diagnostics>>(std::move(result));
    }
    return LevelDefinition{std::move(definition), *grid};
}
} // namespace ioj::levels
