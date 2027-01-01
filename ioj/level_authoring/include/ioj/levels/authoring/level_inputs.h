#pragma once

#include "ioj/levels/entity_spawn_definition.h"
#include "ioj/levels/identifiers.h"
#include "ioj/levels/level_camera_definition.h"
#include "ioj/levels/logic_definition.h"
#include "ioj/levels/mine_placements.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/settings.h"
#include "ioj/virtual_array.h"

#include <array>
#include <optional>
#include <string_view>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
namespace ioj::levels::authoring {
struct LevelInput {
    LevelId id{};
    EntityId player{};
    std::optional<ioj::levels::LevelCameraDefinition> camera{};
    ioj::settings::Settings settings{};
    LogicDefinition logic{};
    VirtualArray<MinePlacement> mines{};
    VirtualArray<Minefield> minefields{};
    VirtualArray<EntitySpawnDefinition> entities{};
};
} // namespace ioj::levels::authoring
namespace ioj::s7 {
template <>
struct RecordSchema<levels::authoring::LevelInput> {
    static constexpr std::string_view tag{"level"};
    static constexpr std::array<std::string_view, 8> field_names{
        "id", "player", "camera", "settings", "logic", "mines", "minefields", "entities"};
};
template <>
struct TypeReader<levels::authoring::LevelInput>;
} // namespace ioj::s7

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
