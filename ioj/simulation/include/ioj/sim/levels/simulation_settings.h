#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/collision/collision_geometry.h>
namespace ioj::sim {
struct LevelSimInitData;
namespace player {
struct PlayerSpawnData;
}

// Validate the complete result after all default and level overrides have been applied.
[[nodiscard]] auto validate_settings(settings::Settings const& settings)
    -> std::expected<void, levels::Diagnostics>;

auto make_entity_bounds(settings::EntityGeometry const& geometry) -> collision::EntityAABBs;

// Apply the effective authored tuning and entity geometry.
void apply_settings(settings::Settings const& settings,
                    collision::ValidCollisionGridSpec grid,
                    LevelSimInitData& target);
void apply_settings(settings::Settings const& settings, player::PlayerSpawnData& target);
}
