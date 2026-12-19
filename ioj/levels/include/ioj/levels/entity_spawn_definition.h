#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/levels/entity_archetype.h"
#include "ioj/levels/identifiers.h"
#include "ioj/levels/team.h"
#include "ioj/math_types.h"
#include "ioj/rotator_types.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/simulation_constraints.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
namespace ioj::levels {
struct EntitySpawnDefinition {
    bool operator==(EntitySpawnDefinition const&) const = default;
    EntityId id{};
    EntityArchetype archetype{EntityArchetype::PlayerFighter};
    Team team{};
    Vector3f position{};
    Rotator3d rotation{};
    ioj::NonNegativeFinite<double> spawn_time_seconds{0};
    std::optional<ioj::settings::PositiveHealth> health{};
    std::optional<ioj::NonNegative<std::int32_t>> laser_damage{};
    std::optional<ioj::NonNegativeFinite<float>> initial_spawn_delay{};
    std::optional<ioj::NonNegativeFinite<float>> spawn_cooldown{};
};
} // namespace ioj::levels
namespace ioj::s7 {
template <>
struct RecordSchema<levels::EntitySpawnDefinition> {
    static constexpr std::string_view tag{"entity"};
    static constexpr std::array<std::string_view, 10> field_names{"id",
                                                                  "archetype",
                                                                  "team",
                                                                  "position",
                                                                  "rotation",
                                                                  "spawn-time-seconds",
                                                                  "health",
                                                                  "laser-damage",
                                                                  "initial-spawn-delay",
                                                                  "spawn-cooldown"};
};
template <>
struct TypeReader<levels::EntitySpawnDefinition>;
} // namespace ioj::s7

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
