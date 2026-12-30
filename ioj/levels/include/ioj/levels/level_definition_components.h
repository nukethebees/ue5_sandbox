#pragma once

#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/level_camera_definition.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/levels/logic_definition.h>
#include <ioj/levels/mine_placements.h>
#include <ioj/settings/settings.h>
#include <ioj/virtual_array.h>

#include <optional>
#include <vector>

namespace ioj::levels {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// Assemble mutable authoring inputs before LevelDefinition::make validates them.
struct LevelDefinitionComponents {
    LevelMetadata metadata{};
    std::vector<LevelId> unlock_level_ids{};
    EntityId player_entity_id{};
    std::optional<LevelCameraDefinition> camera{};
    LogicDefinition logic{};
    VirtualArray<EntitySpawnDefinition> entities{};
    VirtualArray<MinePlacement> mines{};
    VirtualArray<Minefield> minefields{};
    settings::Settings settings{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
