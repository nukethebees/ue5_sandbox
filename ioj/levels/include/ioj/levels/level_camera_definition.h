#pragma once

#include "ioj/levels/identifiers.h"
#include "ioj/math_types.h"
#include "ioj/s7/record_schema.h"
#include "ioj/virtual_array.h"

#include <array>
#include <string_view>
namespace ioj::levels {
struct LevelCameraDefinition {
    static constexpr std::array<std::string_view, 3> member_names{
        "target_entity_ids", "offset_direction", "distance"};
    VirtualArray<EntityId> target_entity_ids{};
    Vector3f offset_direction{};
    double distance{0.0};
};
} // namespace ioj::levels
namespace ioj::s7 {
template <>
struct RecordSchema<levels::LevelCameraDefinition> {
    static constexpr std::string_view tag{"camera"};
    static constexpr std::array<std::string_view, 3> field_names{
        "target-entity-ids", "offset-direction", "distance"};
};
} // namespace ioj::s7
