#include <ioj/sim/levels/simulation_settings.h>

#include <ioj/expected.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/fighter_launch_column.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/time/sim_time.h>
#include <ioj/vector_value_math.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace ioj::sim {
auto make_grid_spec(OverlapResponseConfig const& settings) -> collision::CollisionGridSpec {
    return {collision::calculate_grid_dimensions(settings.level_size, settings.cell_size),
            settings.cell_size};
}

auto make_entity_bounds(settings::EntityGeometry const& geometry) -> collision::EntityAABBs {
    collision::EntityAABBs result;
    auto set_bounds = [&](EntityType type, settings::MeshBounds const& bounds) {
        result.set_centre(type, bounds.centre);
        result.set_half_extents(type, bounds.half_extents);
    };
    set_bounds(EntityType::PlayerShip, geometry.player_ship);
    set_bounds(EntityType::CapitalShip, geometry.capital_ship);
    set_bounds(EntityType::Fighter, geometry.fighter);
    set_bounds(EntityType::Turret, geometry.turret);
    set_bounds(EntityType::Missile, geometry.missile);
    set_bounds(EntityType::Mine, geometry.mine);
    return result;
}

auto validate_settings(settings::Settings const& settings)
    -> std::expected<void, levels::Diagnostics> {
    levels::Diagnostics errors;
    auto check =
        [&](bool const valid, std::string_view const path, std::string_view const message) {
            if (!valid) {
                errors.emplace_back(
                    levels::DiagnosticCode::InvalidNumber, std::string{path}, std::string{message});
            }
        };
    auto const capacities{concurrent_capacities(settings.entity_limits)};
    for (auto const type : EnumTraits<EntityType>::values) {
        check(capacities[type] <= entity_lifetime_capacities[type],
              "entity-limits",
              "Concurrent limit exceeds the lifetime ID budget");
    }

    auto const tick_rate{settings.tick.tick_rate};
    auto frequency = [&](PositiveFinite<float> value, std::string_view path) {
        auto const ticks{std::ceil(tick_rate.hz() / value)};
        check(ticks >= 1 && ticks <= std::numeric_limits<std::int16_t>::max(),
              path,
              "Tick period is outside the countdown range");
    };
    auto cooldown = [&](NonNegativeFinite<float> value, std::string_view path) {
        check(
            try_duration_to_tick_period<std::int16_t>(tick_rate, Duration::make(value)).has_value(),
            path,
            "Tick period is outside the countdown range");
    };

    check(settings.mines.explosion.damage >= 0,
          "mines.explosion.damage",
          "Expected nonnegative damage");
    check(settings.missiles.explosion.damage >= 0,
          "missiles.explosion.damage",
          "Expected nonnegative damage");
    auto const& launch_points{settings.entity_geometry.fighter_launch_points};
    if (!settings.entity_definitions.capital_ship.launch_point_pattern.empty()) {
        check(!launch_points.empty(),
              "entity-geometry.fighter-launch-points",
              "Export capital launch sockets for the configured pattern");
    }
    check(std::in_range<std::uint16_t>(launch_points.size()),
          "entity-geometry.fighter-launch-points",
          "A launch wave supports up to 65535 points");
    for (auto const& point : launch_points) {
        check(std::abs(size_squared(point.direction) - 1.f) < 0.0001f,
              "entity-geometry.fighter-launch-points",
              "Launch direction must be a unit vector");
    }

    auto const& fighters{settings.fighters};
    frequency(settings.turrets.target_refresh_frequency, "turrets.target-refresh-frequency");
    frequency(fighters.avoidance_clear_update_frequency,
              "fighters.avoidance-clear-update-frequency");
    frequency(fighters.avoidance_update_frequency, "fighters.avoidance-update-frequency");
    frequency(fighters.avoidance_active_update_frequency,
              "fighters.avoidance-active-update-frequency");
    frequency(fighters.avoidance_immediate_update_frequency,
              "fighters.avoidance-immediate-update-frequency");
    check(fighters.avoidance_clear_update_frequency <= fighters.avoidance_update_frequency &&
              fighters.avoidance_update_frequency <= fighters.avoidance_active_update_frequency &&
              fighters.avoidance_active_update_frequency <=
                  fighters.avoidance_immediate_update_frequency,
          "fighters.avoidance-update-frequency",
          "Avoidance frequencies must increase with risk");
    cooldown(fighters.attack_retry_cooldown, "fighters.attack-retry-cooldown");
    cooldown(fighters.laser.fire_cooldown, "fighters.laser.fire-cooldown");
    cooldown(settings.turrets.laser.fire_cooldown, "turrets.laser.fire-cooldown");

    check(collision::is_configured(make_grid_spec(settings.collision_grid)),
          "collision-grid",
          "Expected positive grid dimensions with a representable cell count");

    if (!errors.empty()) {
        return ioj::err<std::expected<void, levels::Diagnostics>>(std::move(errors));
    }
    return {};
}

namespace {
auto transform(settings::AttachmentTransform const& value) -> Transform3f {
    return {Quaternion4f{value.rotation}, value.location, value.scale};
}
}

void apply_settings(settings::Settings const& settings, LevelSimInitData& target) {
    target.entity_limits = settings.entity_limits;
    target.clock_settings = settings.tick;
    target.lasers = settings.laser_projectiles;
    target.missiles = settings.missiles;
    target.mines = settings.mines;
    target.collision.overlap_response = settings.collision_grid;

    target.fighters = settings.fighters;
    target.capital_ships = settings.capital_ships;
    target.turrets = settings.turrets;

    auto const& geometry{settings.entity_geometry};
    target.collision.entity_bounds = make_entity_bounds(geometry);
    target.column_launch_count = 0;
    target.fighter_launch_points.clear();
    if (settings.entity_definitions.capital_ship.launch_point_pattern.empty()) {
        target.column_launch_count = default_column_launch_count;
    } else {
        target.fighter_launch_points = geometry.fighter_launch_points;
    }
    target.fighters.fire_point_distance = geometry.fighter_fire_point_distance;
    target.turrets.fire_point_offset = settings.entity_definitions.turret.fire_point;

    target.collision.grid_spec = make_grid_spec(settings.collision_grid);
    if (target.player) {
        apply_settings(settings, *target.player);
    }
}

void apply_settings(settings::Settings const& settings, player::PlayerSpawnData& target) {
    auto const& geometry{settings.entity_geometry};
    target.body_transform = transform(geometry.player_body);
    target.left_socket = transform(geometry.player_left_socket);
    target.middle_socket = transform(geometry.player_middle_socket);
    target.right_socket = transform(geometry.player_right_socket);
    target.config = settings.player_ship;
    target.health = ShipHealth{settings.player_ship.health};
    target.laser_mode = settings.player_ship.laser_mode;
    target.laser_trigger_mode = settings.player_ship.laser_trigger_mode;
}
}
