#pragma once

#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/vector_views.h>

#include <cstdint>
#include <span>

namespace ioj::presentation {
using ::ioj::Team;
using ::ioj::Vector3f;
using ::ioj::sim::EntityId;
using ::ioj::sim::EntityType;
using ::ioj::sim::Health;
// All columns are in display order and expire after presentation.
// Static/indestructible owners omit columns whose values are constant.
struct AgentDisplayBatch {
    auto num() const noexcept -> std::uint32_t { return locations.size(); }
    auto health(std::uint32_t index) const -> Health {
        return healths.empty() ? Health{1000000} : healths[index];
    }
    auto team(std::uint32_t index) const -> Team {
        return teams.empty() ? Team::White : teams[index];
    }
    auto velocity(std::uint32_t index) const -> Vector3f {
        return velocities.size() == 0 ? Vector3f{} : velocities[index];
    }

    EntityType type{};
    std::span<EntityId const> ids;
    Vec3fView<true> locations;
    Vec3fView<true> velocities;
    std::span<Health const> healths;
    std::span<Team const> teams;
};
inline auto display_entity_count(std::span<AgentDisplayBatch const> batches) -> std::uint32_t {
    std::uint32_t count{};
    for (auto const& batch : batches) {
        count += batch.num();
    }
    return count;
}
}
