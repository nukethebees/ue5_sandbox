#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_id.h>

#include <cstddef>
#include <cstdint>

namespace ioj::sim {
using EntityTypeSizes = EnumArray<std::uint32_t, EntityType>;

inline constexpr EntityTypeSizes entity_lifetime_capacities{[] {
    EntityTypeSizes capacities;
    capacities[EntityType::PlayerShip] = 1;
    capacities[EntityType::CapitalShip] = 20'000;
    capacities[EntityType::Turret] = 50'000;
    capacities[EntityType::Fighter] = 500'000;
    capacities[EntityType::TubeSpinner] = 1'000;
    capacities[EntityType::RepairCraft] = 20'000;
    for (auto type : entity_type_infrastructure_values) {
        capacities[type] = 4096;
    }
    capacities[EntityType::Missile] = 100'000;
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
static_assert(entity_identity_capacity <= EntityId::index_layout.value_mask);

[[nodiscard]] inline constexpr auto is_entity_identity_offset(EntityId const id) noexcept -> bool {
    if (!id.is_valid()) {
        return false;
    }
    auto const type{id.entity_type()};
    auto const offset{id.index()};
    return offset < entity_lifetime_capacities[type];
}
}
