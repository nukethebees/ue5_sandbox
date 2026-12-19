#pragma once

#include "ioj/math_types.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <string>
#include <string_view>
namespace ioj::settings {
struct CapitalShipDefinition {
    static constexpr std::array<std::string_view, 1> member_names{"launch_point_pattern"};
    bool operator==(CapitalShipDefinition const&) const = default;
    std::string launch_point_pattern{};
};
struct TurretDefinition {
    static constexpr std::array<std::string_view, 1> member_names{"fire_point"};
    bool operator==(TurretDefinition const&) const = default;
    Vector3f fire_point{0.f, 0.f, 1560.f};
};
struct EntityDefinitions {
    static constexpr std::array<std::string_view, 2> member_names{"capital_ship", "turret"};
    bool operator==(EntityDefinitions const&) const = default;
    CapitalShipDefinition capital_ship{};
    TurretDefinition turret{};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::CapitalShipDefinition> {
    static constexpr std::string_view tag{"capital-ship-definition"};
    static constexpr std::array<std::string_view, 1> field_names{"launch-point-pattern"};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<settings::TurretDefinition> {
    static constexpr std::string_view tag{"turret-definition"};
    static constexpr std::array<std::string_view, 1> field_names{"fire-point"};
};
template <>
struct TypeReader<settings::TurretDefinition>;
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<settings::EntityDefinitions> {
    static constexpr std::string_view tag{"entity-definitions"};
    static constexpr std::array<std::string_view, 2> field_names{"capital-ship", "turret"};
};
} // namespace ioj::s7
