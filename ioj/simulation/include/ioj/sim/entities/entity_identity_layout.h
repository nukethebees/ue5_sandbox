#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_id.h>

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

[[nodiscard]] constexpr auto is_entity_identity_offset(EntityId const id) noexcept -> bool {
    if (!id.is_valid()) {
        return false;
    }
    auto const type{id.entity_type()};
    auto const offset{id.index()};
    return offset < entity_lifetime_capacities[type];
}
}
