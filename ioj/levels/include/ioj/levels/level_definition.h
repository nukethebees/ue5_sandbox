#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/level_camera_definition.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/levels/logic_definition.h>
#include <ioj/levels/mine_placements.h>
#include <ioj/settings/settings.h>
#include <ioj/virtual_array.h>

#include <cstddef>
#include <optional>
#include <span>

namespace ioj::levels {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// Own a validated definition. Construction verifies values and cross-component references.
class LevelDefinition {
  public:
    LevelDefinition(LevelMetadata metadata,
                    VirtualArray<LevelId> unlock_level_ids,
                    EntityId player_entity_id,
                    std::optional<LevelCameraDefinition> camera,
                    LogicDefinition logic,
                    VirtualArray<EntitySpawnDefinition> entities,
                    VirtualArray<MinePlacement> mines,
                    VirtualArray<Minefield> minefields,
                    settings::Settings settings);

    [[nodiscard]] auto metadata() const -> LevelMetadata const& { return metadata_; }
    [[nodiscard]] auto unlock_level_ids() const -> std::span<LevelId const> {
        return unlock_level_ids_;
    }
    [[nodiscard]] auto player_entity_id() const -> EntityId const& { return player_entity_id_; }
    [[nodiscard]] auto camera() const -> std::optional<LevelCameraDefinition> const& {
        return camera_;
    }
    [[nodiscard]] auto logic() const -> LogicDefinition const& { return logic_; }
    [[nodiscard]] auto entities() const -> std::span<EntitySpawnDefinition const> {
        return entities_;
    }
    auto mines() const -> std::span<MinePlacement const> { return mines_; }
    auto minefields() const -> std::span<Minefield const> { return minefields_; }
    [[nodiscard]] auto settings() const -> settings::Settings const& { return settings_; }
    [[nodiscard]] auto grid_spec() const -> sim::ValidCollisionGridSpec { return grid_spec_; }
    // Require an entity ID belonging to this definition.
    [[nodiscard]] auto entity(EntityId const& id) const -> EntitySpawnDefinition const&;
  private:
    LevelMetadata metadata_;
    VirtualArray<LevelId> unlock_level_ids_;
    EntityId player_entity_id_;
    std::optional<LevelCameraDefinition> camera_;
    LogicDefinition logic_;
    VirtualArray<EntitySpawnDefinition> entities_;
    VirtualArray<MinePlacement> mines_;
    VirtualArray<Minefield> minefields_;
    settings::Settings settings_;
    sim::ValidCollisionGridSpec grid_spec_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

[[nodiscard]] auto participating_team_count(LevelDefinition const& definition) -> std::size_t;

} // namespace ioj::levels
