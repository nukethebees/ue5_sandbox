#include "validation.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace ioj::levels::detail {
namespace {
auto owner(EntitySpawnDefinition const& entity, std::size_t const index) -> std::string {
    return entity.id.empty() ? std::format("Entity at row {}", index)
                             : std::format("Entity '{}'", entity.id.value);
}
}

auto validate_entities(LevelDefinitionComponents const& definition, Diagnostics& result) -> IdSet {
    IdSet entity_ids;
    entity_ids.reserve(definition.entities.size());
    auto const entity_count{definition.entities.size()};
    for (std::size_t index{}; index < entity_count; ++index) {
        auto const& entity{definition.entities[index]};
        auto const entity_owner{owner(entity, index)};
        auto const error_begin{result.size()};
        auto const is_player{!definition.player_entity_id.empty() &&
                             entity.id == definition.player_entity_id};

        if (!entity.id.empty() && !entity_ids.insert(entity.id).second) {
            result.emplace_back(DiagnosticCode::DuplicateEntityId,
                                "level.entities.id",
                                std::format("{} duplicates authored entity id '{}'",
                                            entity_owner,
                                            entity.id.value));
        }

        if ((entity.team.has_value() == is_unowned(entity.archetype)) ||
            (entity.team && !std::ranges::contains(EnumTraits<Team>::values, *entity.team))) {
            result.emplace_back(DiagnosticCode::UnsupportedTeam,
                                "level.entities.team",
                                std::format("{} {}",
                                            entity_owner,
                                            is_unowned(entity.archetype)
                                                ? "must omit its team"
                                                : "requires a valid team"));
        }

        if (!std::ranges::contains(EnumTraits<EntityArchetype>::values, entity.archetype)) {
            result.emplace_back(DiagnosticCode::UnsupportedArchetype,
                                "level.entities.archetype",
                                std::format("{} has an invalid archetype", entity_owner));
        } else if (is_player != (entity.archetype == EntityArchetype::PlayerFighter)) {
            result.emplace_back(
                DiagnosticCode::ArchetypeRoleMismatch,
                "level.entities.archetype",
                std::format("{} has an archetype incompatible with its player role", entity_owner));
        }

        auto const placement_is_finite{
            is_finite(entity.position) && std::isfinite(entity.rotation.pitch) &&
            std::isfinite(entity.rotation.yaw) && std::isfinite(entity.rotation.roll)};
        if (!placement_is_finite) {
            result.emplace_back(
                DiagnosticCode::InvalidPlacement,
                "level.entities.position",
                std::format("{} has a non-finite position or rotation", entity_owner));
        }
        if (is_player && entity.spawn_time_seconds != 0.0) {
            result.emplace_back(DiagnosticCode::DelayedPlayerSpawn,
                                "level.entities.spawn-at",
                                "The player entity must spawn at time zero");
        }

        if (entity.health && (entity.archetype == EntityArchetype::Mine ||
                              (entity.archetype == EntityArchetype::Asteroid &&
                               entity.health->get().value() != 1))) {
            result.emplace_back(DiagnosticCode::UnknownProperty,
                                "level.entities.health",
                                "Mines have no health and asteroids have one hit point");
        }
        if (entity.health && entity.archetype == EntityArchetype::Fighter) {
            result.emplace_back(DiagnosticCode::UnknownProperty,
                                "level.entities.health",
                                "Fighters use the configured fighter health");
        }
        if (entity.initial_fire_point && entity.archetype != EntityArchetype::TubeSpinner) {
            result.emplace_back(DiagnosticCode::UnknownProperty,
                                "level.entities.initial-fire-point",
                                "Initial fire point requires a tube spinner");
        }
        if (entity.archetype == EntityArchetype::TubeSpinner) {
            if (entity.team != Team::White) {
                result.emplace_back(DiagnosticCode::UnsupportedTeam,
                                    "level.entities.team",
                                    "Tube spinners use the white team");
            }
            if (entity.rotation.pitch != 0.0 || entity.rotation.roll != 0.0) {
                result.emplace_back(DiagnosticCode::InvalidPlacement,
                                    "level.entities.rotation",
                                    "Tube spinners support yaw rotation only");
            }
            if (entity.health) {
                result.emplace_back(DiagnosticCode::UnknownProperty,
                                    "level.entities.health",
                                    "Tube spinners do not support health overrides");
            }
        }
        if (entity.archetype != EntityArchetype::StaticTurret) {
            if (entity.laser_damage) {
                result.emplace_back(DiagnosticCode::UnknownProperty,
                                    "level.entities.laser-damage",
                                    "Laser damage overrides require a static turret");
            }
            if (entity.weapon) {
                result.emplace_back(DiagnosticCode::UnknownProperty,
                                    "level.entities.weapon",
                                    "Weapon selection requires a static turret");
            }
            if (entity.beam_damage_per_second) {
                result.emplace_back(DiagnosticCode::UnknownProperty,
                                    "level.entities.beam-damage-per-second",
                                    "Beam damage overrides require a static turret");
            }
            if (entity.beam_max_distance) {
                result.emplace_back(DiagnosticCode::UnknownProperty,
                                    "level.entities.beam-max-distance",
                                    "Beam distance overrides require a static turret");
            }
            if (entity.beam_radius) {
                result.emplace_back(DiagnosticCode::UnknownProperty,
                                    "level.entities.beam-radius",
                                    "Beam radius overrides require a static turret");
            }
        }
        if (entity.archetype != EntityArchetype::CapitalShip &&
            (entity.initial_spawn_delay || entity.spawn_cooldown)) {
            result.emplace_back(DiagnosticCode::UnknownProperty,
                                "level.entities",
                                "Fighter spawn overrides require a capital ship");
        }

        auto const error_end{result.size()};
        for (auto error_index{error_begin}; error_index < error_end; ++error_index) {
            auto& path{result[error_index].node_path};
            path.insert(std::string_view{"level.entities"}.size(), std::format("[{}]", index));
        }
    }

    if (!definition.player_entity_id.empty() && !entity_ids.contains(definition.player_entity_id)) {
        result.emplace_back(
            DiagnosticCode::PlayerEntityNotFound,
            "level.player",
            std::format("Player entity '{}' is not declared", definition.player_entity_id.value));
    }
    return entity_ids;
}
}
