#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/levels/level_definition_components.h>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ioj::levels {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// Own a validated definition. Construction verifies values and cross-component references.
class LevelDefinition {
    LevelDefinition(LevelDefinitionComponents components,
                    sim::collision::ValidCollisionGridSpec grid_spec)
        : metadata_{std::move(components.metadata)}
        , unlock_level_ids_{std::move(components.unlock_level_ids)}
        , player_entity_id_{std::move(components.player_entity_id)}
        , camera_{std::move(components.camera)}
        , logic_{std::move(components.logic)}
        , entities_{std::move(components.entities)}
        , static_collision_{std::move(components.static_collision)}
        , mines_{std::move(components.mines)}
        , minefields_{std::move(components.minefields)}
        , settings_{std::move(components.settings)}
        , grid_spec_{grid_spec} {}
  public:
    [[nodiscard]] static auto make(LevelDefinitionComponents definition)
        -> std::expected<LevelDefinition, Diagnostics>;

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
    [[nodiscard]] auto static_collision() const -> std::span<WorldAabb const> {
        return static_collision_;
    }
    [[nodiscard]] auto settings() const -> settings::Settings const& { return settings_; }
    [[nodiscard]] auto grid_spec() const -> sim::collision::ValidCollisionGridSpec {
        return grid_spec_;
    }
    // Require an entity ID belonging to this definition.
    [[nodiscard]] auto entity(EntityId const& id) const -> EntitySpawnDefinition const&;
  private:
    LevelMetadata metadata_;
    std::vector<LevelId> unlock_level_ids_;
    EntityId player_entity_id_;
    std::optional<LevelCameraDefinition> camera_;
    LogicDefinition logic_;
    std::vector<EntitySpawnDefinition> entities_;
    std::vector<WorldAabb> static_collision_;
    std::vector<MinePlacement> mines_;
    std::vector<Minefield> minefields_;
    settings::Settings settings_;
    sim::collision::ValidCollisionGridSpec grid_spec_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

[[nodiscard]] auto participating_team_count(LevelDefinition const& definition) -> std::size_t;

} // namespace ioj::levels
