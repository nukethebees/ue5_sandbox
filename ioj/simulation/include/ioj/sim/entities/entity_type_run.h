#pragma once

#include <ioj/sim/entities/entity_id.h>

#include <cstdint>
#include <span>

namespace ioj::sim {
struct EntityTypeRun {
    EntityType type;
    std::span<EntityId const> ids;
    std::uint32_t offset{};
    std::span<std::uint32_t const> order{};

    auto caller_index(std::uint32_t i) const noexcept -> std::uint32_t {
        return order.empty() ? offset + i : order[offset + i];
    }
};
} // namespace ioj::sim
