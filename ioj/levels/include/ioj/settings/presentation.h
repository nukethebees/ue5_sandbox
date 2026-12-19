#pragma once

#include "ioj/s7/record_schema.h"
#include "ioj/settings/capital_presentation.h"
#include "ioj/settings/entity_overlay.h"
#include "ioj/settings/explosion_effect.h"
#include "ioj/settings/fighter_presentation.h"
#include "ioj/settings/laser_presentation.h"
#include "ioj/settings/player_presentation.h"
#include "ioj/settings/presentation_styles.h"
#include "ioj/settings/spark_settings.h"
#include "ioj/settings/turret_presentation.h"

#include <array>
#include <string_view>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
namespace ioj::settings {
struct Presentation {
    static constexpr std::array<std::string_view, 14> member_names{"team_colours",
                                                                   "aiming_cursor",
                                                                   "collision_visualization",
                                                                   "gpu_sparks",
                                                                   "player_ship",
                                                                   "mine_explosion",
                                                                   "missile_explosion",
                                                                   "laser_projectiles",
                                                                   "fighter_debug_locations",
                                                                   "turret_debug_entities",
                                                                   "turrets",
                                                                   "fighters",
                                                                   "capital_ships",
                                                                   "entity_overlay"};
    bool operator==(Presentation const&) const = default;
    TeamColours team_colours{};
    AimingCursor aiming_cursor{};
    CollisionVisualization collision_visualization{};
    presentation::SparkRendererSettings gpu_sparks{};
    PlayerPresentation player_ship{};
    ExplosionEffect mine_explosion{5000.f, 1.f};
    ExplosionEffect missile_explosion{3000.f, 0.8f};
    LaserPresentation laser_projectiles{};
    bool fighter_debug_locations{false};
    bool turret_debug_entities{false};
    TurretPresentation turrets{};
    FighterPresentation fighters{};
    CapitalPresentation capital_ships{};
    EntityOverlay entity_overlay{};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::Presentation> {
    static constexpr std::string_view tag{"presentation"};
    static constexpr std::array<std::string_view, 14> field_names{"team-colours",
                                                                  "aiming-cursor",
                                                                  "collision-visualization",
                                                                  "gpu-sparks",
                                                                  "player-ship",
                                                                  "mine-explosion",
                                                                  "missile-explosion",
                                                                  "laser-projectiles",
                                                                  "fighter-debug-locations",
                                                                  "turret-debug-entities",
                                                                  "turrets",
                                                                  "fighters",
                                                                  "capital-ships",
                                                                  "entity-overlay"};
};
} // namespace ioj::s7

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
