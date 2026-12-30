#pragma once

#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/collision/entity_aabbs.h>

#include <expected>

namespace ioj::sim {
struct LevelSimInitData;
namespace player {
struct PlayerSpawnData;
}

// Validate the complete result after all default and level overrides have been applied.
[[nodiscard]] auto validate_settings(settings::Settings const& settings) noexcept
    -> std::expected<void, levels::Diagnostics>;

auto make_entity_bounds(settings::EntityGeometry const& geometry) noexcept -> EntityAABBs;

// Apply the effective authored tuning and entity geometry.
void apply_settings(settings::Settings const& settings,
                    ValidCollisionGridSpec grid,
                    LevelSimInitData& target) noexcept;
void apply_settings(settings::Settings const& settings, player::PlayerSpawnData& target) noexcept;
}
