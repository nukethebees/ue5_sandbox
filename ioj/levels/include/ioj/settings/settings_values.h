#pragma once

#include "ioj/gfx/starfield_settings.h"
#include "ioj/s7/record_schema.h"
#include "ioj/settings/entity_definitions.h"
#include "ioj/settings/entity_geometry.h"
#include "ioj/settings/entity_limits.h"
#include "ioj/settings/ordnance.h"
#include "ioj/settings/presentation.h"
#include "ioj/settings/tick_settings.h"
#include "ioj/sim/capital_ships/capital_ship_sim_config.h"
#include "ioj/sim/collision/overlap_response_config.h"
#include "ioj/sim/fighters/fighter_sim_config.h"
#include "ioj/sim/lasers/laser_sim_config.h"
#include "ioj/sim/levels/hud_settings.h"
#include "ioj/sim/player/player_sim_config.h"
#include "ioj/sim/turrets/turret_sim_config.h"

#include <array>
#include <string_view>
namespace ioj::settings {
struct SettingsValues {
    static constexpr std::array<std::string_view, 15> member_names{"entity_definitions",
                                                                   "entity_geometry",
                                                                   "entity_limits",
                                                                   "tick",
                                                                   "player_ship",
                                                                   "laser_projectiles",
                                                                   "mines",
                                                                   "missiles",
                                                                   "capital_ships",
                                                                   "fighters",
                                                                   "turrets",
                                                                   "collision_grid",
                                                                   "hud",
                                                                   "presentation",
                                                                   "starfield"};
    bool operator==(SettingsValues const&) const = default;
    EntityDefinitions entity_definitions{};
    EntityGeometry entity_geometry{};
    EntityLimits entity_limits{};
    TickSettings tick{};
    sim::PlayerSimConfig player_ship{};
    sim::LaserSimConfig laser_projectiles{};
    Mines mines{};
    Missiles missiles{};
    sim::CapitalShipSimConfig capital_ships{};
    sim::FighterSimConfig fighters{};
    sim::TurretSimConfig turrets{};
    sim::OverlapResponseConfig collision_grid{};
    sim::HudSettings hud{};
    Presentation presentation{};
    ioj::starfield::StarfieldSettings starfield{};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::SettingsValues> {
    static constexpr std::string_view tag{"settings"};
    static constexpr std::array<std::string_view, 15> field_names{"entity-definitions",
                                                                  "entity-geometry",
                                                                  "entity-limits",
                                                                  "tick",
                                                                  "player-ship",
                                                                  "laser-projectiles",
                                                                  "mines",
                                                                  "missiles",
                                                                  "capital-ships",
                                                                  "fighters",
                                                                  "turrets",
                                                                  "collision-grid",
                                                                  "hud",
                                                                  "presentation",
                                                                  "starfield"};
};
} // namespace ioj::s7
