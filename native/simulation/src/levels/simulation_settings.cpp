#include <ioj/sim/levels/simulation_settings.h>

#include <ioj/expected.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/sim_time.h>

#include <limits>
#include <utility>

namespace ioj::sim {
auto make_grid_spec(OverlapResponseConfig const& settings) -> collision::CollisionGridSpec {
    return {collision::calculate_grid_dimensions(settings.level_size, settings.cell_size),
            settings.cell_size,
            settings.chunk_side};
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
    set_bounds(EntityType::TubeSpinner, geometry.tube_spinner);
    set_bounds(EntityType::RepairCraft, geometry.repair_craft);
    set_bounds(EntityType::Mine, geometry.mine);
    set_bounds(EntityType::Asteroid, geometry.asteroid);
    set_bounds(EntityType::ResourceDeposit, geometry.resource_deposit);
    set_bounds(EntityType::PowerNode, geometry.generator);
    result.set_relay_bounds(geometry.relay);
    set_bounds(EntityType::PointsFactory, geometry.points_factory);
    set_bounds(EntityType::ResourceBuilding, geometry.resource_building);
    result.set_producer_bounds(geometry.resource_producer);
    set_bounds(EntityType::Transport, geometry.transport);
    set_bounds(EntityType::MissilePlatform, geometry.missile_platform);
    set_bounds(EntityType::Missile, geometry.missile);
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
    auto const tick_rate{settings.tick.tick_rate};
    auto frequency = [&](PositiveFinite<float> value, std::string_view path) {
        auto const ticks{std::ceil(tick_rate.hz() / value)};
        check(ticks >= 1 && ticks <= std::numeric_limits<std::int16_t>::max(),
              path,
              "Tick period is outside the countdown range");
    };
    auto cooldown = [&](Duration value, std::string_view path) {
        check(try_duration_to_tick_period<std::int16_t>(tick_rate, value).has_value(),
              path,
              "Tick period is outside the countdown range");
    };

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
    cooldown(Duration::make(fighters.attack_retry_cooldown), "fighters.attack-retry-cooldown");
    cooldown(Duration::make(fighters.laser.seconds_between_rounds()),
             "fighters.laser.rounds-per-minute");
    cooldown(Duration::make(settings.tube_spinners.laser.seconds_between_rounds()),
             "tube-spinners.laser.rounds-per-minute");

    check(collision::is_configured(make_grid_spec(settings.collision_grid)),
          "collision-grid",
          "Expected finite positive cells, a power-of-two chunk side from 2 to 64 and both chunk "
          "directories within 256 MiB");
    auto const& influence{settings.influence_grid};
    auto const dimensions{
        collision::calculate_grid_dimensions(influence.level_size, influence.cell_size)};
    check(levels::dense_grid_cell_count_fits(dimensions.x(), dimensions.y(), dimensions.z()),
          "influence-grid",
          "Expected positive influence grid dimensions with a representable dense cell count");
    check(influence.capital_minimum_spacing <= influence.capital_maximum_spacing,
          "influence-grid.capital-maximum-spacing",
          "Maximum capital spacing must be at least the minimum spacing");

    if (!errors.empty()) {
        return ioj::err<std::expected<void, levels::Diagnostics>>(std::move(errors));
    }
    return {};
}

namespace {
auto transform(settings::AttachmentTransform const& value) -> Transform3d {
    return {Quaternion4d{value.rotation}, value.location, value.scale};
}
}

void apply_settings(settings::Settings const& settings, LevelSimInitData& target) {
    target.clock_settings = settings.tick;
    target.lasers = settings.laser_projectiles;
    target.collision.overlap_response = settings.collision_grid;
    target.influence_grid = settings.influence_grid;
    target.aggression = settings.aggression;
    target.economy = settings.economy;
    target.ordnance = settings.ordnance;
    target.entity_geometry = settings.entity_geometry;

    target.fighters = settings.fighters;
    target.capital_ships = settings.capital_ships;
    target.turrets = settings.turrets;
    target.spinners = settings.tube_spinners;
    target.repair_craft = settings.repair_craft;

    auto const& geometry{settings.entity_geometry};
    target.collision.entity_bounds = make_entity_bounds(geometry);
    target.capital_ships.fighter_spawn_slots_relative_transforms.clear();
    for (auto const& slot : geometry.fighter_launch_slots) {
        target.capital_ships.fighter_spawn_slots_relative_transforms.push_back(transform(slot));
    }
    target.fighters.fire_point_distance = geometry.fighter_fire_point_distance;
    target.turrets.fire_point_offset = geometry.turret_fire_point;
    target.spinners.fire_point_offsets.clear();
    for (auto const& point : geometry.spinner_fire_points) {
        target.spinners.fire_point_offsets.push_back(
            {Vector3f{point.location}, Rotator3f{transform(point).rotator()}});
    }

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
