#pragma once

#include <ioj/enum_array.h>
#include <ioj/settings/entity_limits.h>
#include <ioj/sim/entities/entity_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace ioj::sim {
using EntityTypeSizes = EnumArray<std::uint32_t, EntityType>;

inline constexpr std::uint32_t player_capacity{1};
inline constexpr EntityTypeSizes entity_lifetime_capacities{[] {
    EntityTypeSizes capacities{200'000};
    capacities[EntityType::PlayerShip] = player_capacity;
    capacities[EntityType::Fighter] = 500'000;
    return capacities;
}()};

inline auto concurrent_capacities(settings::EntityLimits const& limits) -> EntityTypeSizes {
    EntityTypeSizes result;
    result[EntityType::PlayerShip] = player_capacity;
    result[EntityType::Turret] = static_cast<std::uint32_t>(limits.turrets.get());
    result[EntityType::CapitalShip] = static_cast<std::uint32_t>(limits.capital_ships.get());
    result[EntityType::Fighter] = static_cast<std::uint32_t>(limits.fighters.get());
    result[EntityType::Mine] = static_cast<std::uint32_t>(limits.mines.get());
    result[EntityType::Missile] = static_cast<std::uint32_t>(limits.missiles.get());
    return result;
}

inline constexpr auto team_agent_layout{[] {
    struct TeamAgentLayout {
        EntityTypeSizes offsets{};
        std::uint32_t capacity{};
    };
    TeamAgentLayout layout;
    for (auto const type : entity_type_team_agent_values) {
        layout.offsets[type] = layout.capacity;
        layout.capacity += entity_lifetime_capacities[type];
    }
    return layout;
}()};

[[nodiscard]] inline constexpr auto team_agent_index(EntityId id) noexcept -> std::uint32_t {
    auto const type{id.entity_type()};
    assert(is_team_agent(type));
    return team_agent_layout.offsets[type] + id.index();
}

inline constexpr EntityTypeSizes entity_identity_offsets{[] {
    EntityTypeSizes offsets;
    std::uint32_t offset{};
    for (auto const type : EnumTraits<EntityType>::values) {
        offsets[type] = offset;
        offset += entity_lifetime_capacities[type];
    }
    return offsets;
}()};

inline constexpr std::uint32_t entity_identity_capacity{[] {
    std::uint32_t count{};
    auto const entity_type_count{EntityTypeSizes::size()};
    for (std::size_t i{}; i < entity_type_count; ++i) {
        count += entity_lifetime_capacities[static_cast<EntityType>(i)];
    }
    return count;
}()};
static_assert(entity_identity_capacity <= EntityId::index_layout.value_mask);

[[nodiscard]] constexpr auto is_entity_identity_offset(EntityId const id) noexcept -> bool {
    if (!id.is_valid()) {
        return false;
    }
    auto const type{id.entity_type()};
    auto const offset{id.index()};
    return offset < entity_lifetime_capacities[type];
}
}
