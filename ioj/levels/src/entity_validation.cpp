#include "validation.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <string_view>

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
    for (std::uint32_t index{}; index < entity_count; ++index) {
        auto const& entity{definition.entities[index]};
        auto const entity_owner{owner(entity, index)};
        auto const entity_path{[index](std::string_view suffix) {
            return std::format("level.entities[{}]{}", index, suffix);
        }};

        auto const is_player{!definition.player_entity_id.empty() &&
                             entity.id == definition.player_entity_id};

        if (!entity.id.empty() && !entity_ids.insert(entity.id).second) {
            result.add(DiagnosticCode::DuplicateEntityId,
                       entity_path(".id"),
                       std::format(
                           "{} duplicates authored entity id '{}'", entity_owner, entity.id.value));
        }

        if (!std::ranges::contains(EnumTraits<Team>::values, entity.team)) {
            result.add(DiagnosticCode::UnsupportedTeam,
                       entity_path(".team"),
                       std::format("{} has an invalid team", entity_owner));
        }

        if (!std::ranges::contains(EnumTraits<EntityArchetype>::values, entity.archetype)) {
            result.add(DiagnosticCode::UnsupportedArchetype,
                       entity_path(".archetype"),
                       std::format("{} has an invalid archetype", entity_owner));
        } else if (is_player != (entity.archetype == EntityArchetype::PlayerFighter)) {
            result.add(
                DiagnosticCode::ArchetypeRoleMismatch,
                entity_path(".archetype"),
                std::format("{} has an archetype incompatible with its player role", entity_owner));
        }

        auto const placement_is_finite{
            is_finite(entity.position) && std::isfinite(entity.rotation.pitch) &&
            std::isfinite(entity.rotation.yaw) && std::isfinite(entity.rotation.roll)};
        if (!placement_is_finite) {
            result.add(DiagnosticCode::InvalidPlacement,
                       entity_path(".position"),
                       std::format("{} has a non-finite position or rotation", entity_owner));
        }
        if (is_player && entity.spawn_time_seconds != 0.0) {
            result.add(DiagnosticCode::DelayedPlayerSpawn,
                       entity_path(".spawn-time-seconds"),
                       "The player entity must spawn at time zero");
        }

        if (entity.health && entity.archetype == EntityArchetype::Fighter) {
            result.add(DiagnosticCode::UnknownProperty,
                       entity_path(".health"),
                       "Fighters use the configured fighter health");
        }
        if (entity.laser_damage && entity.archetype != EntityArchetype::StaticTurret) {
            result.add(DiagnosticCode::UnknownProperty,
                       entity_path(".laser-damage"),
                       "Laser damage overrides require a static turret");
        }
        if (entity.archetype != EntityArchetype::CapitalShip &&
            (entity.initial_spawn_delay || entity.spawn_cooldown)) {
            result.add(DiagnosticCode::UnknownProperty,
                       entity_path(""),
                       "Fighter spawn overrides require a capital ship");
        }
    }

    if (!definition.player_entity_id.empty() && !entity_ids.contains(definition.player_entity_id)) {
        result.add(
            DiagnosticCode::PlayerEntityNotFound,
            "level.player",
            std::format("Player entity '{}' is not declared", definition.player_entity_id.value));
    }
    return entity_ids;
}
}
