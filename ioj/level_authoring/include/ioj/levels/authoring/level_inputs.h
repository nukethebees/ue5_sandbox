#pragma once

#include "ioj/levels/authoring/positional_inputs.h"
#include "ioj/levels/entity_spawn_definition.h"
#include "ioj/levels/identifiers.h"
#include "ioj/levels/level_camera_definition.h"
#include "ioj/levels/logic_definition.h"
#include "ioj/levels/mine_placements.h"
#include "ioj/s7/ast_result.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/settings.h"
#include <ioj/world_aabb.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
namespace ioj::levels::authoring {
struct LevelInput {
    LevelId id{};
    std::string title{};
    std::string description{""};
    std::optional<float> par_time{};
    std::vector<ioj::levels::authoring::UnlockInput> unlock{};
    EntityId player{};
    std::optional<ioj::levels::LevelCameraDefinition> camera{};
    ioj::settings::Settings settings{};
    LogicDefinition logic{};
    std::vector<ioj::WorldAABB> static_collision{};
    std::vector<ioj::levels::MinePlacement> mines{};
    std::vector<ioj::levels::Minefield> minefields{};
    std::vector<ioj::levels::EntitySpawnDefinition> entities{};
};
struct CatalogInput {
    std::vector<ioj::s7::ReadResult<std::string>> levels{};
    std::vector<ioj::s7::ReadResult<std::string>> campaigns{};
};
} // namespace ioj::levels::authoring
namespace ioj::s7 {
template <>
struct RecordSchema<levels::authoring::LevelInput> {
    static constexpr std::string_view tag{"level"};
    static constexpr std::array<std::string_view, 13> field_names{"id",
                                                                  "title",
                                                                  "description",
                                                                  "par-time",
                                                                  "unlock",
                                                                  "player",
                                                                  "camera",
                                                                  "settings",
                                                                  "logic",
                                                                  "static-collision",
                                                                  "mines",
                                                                  "minefields",
                                                                  "entities"};
};
template <>
struct TypeReader<levels::authoring::LevelInput>;
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::authoring::CatalogInput> {
    static constexpr std::string_view tag{"catalog"};
    static constexpr std::array<std::string_view, 2> field_names{"levels", "campaigns"};
};
} // namespace ioj::s7

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
