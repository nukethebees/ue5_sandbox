#include <ioj/levels/configuration_validation.h>

#include <ioj/constrained_numbers.h>
#include <ioj/gfx/starfield_settings.h>
#include <ioj/settings/entity_definitions.h>
#include <ioj/settings/entity_overlay.h>
#include <ioj/settings/explosion_effect.h>
#include <ioj/settings/presentation.h>
#include <ioj/settings/space_dust.h>
#include <ioj/vector_value_math.h>

#include <cmath>
#include <cstddef>
#include <format>
#include <string>

namespace ioj::levels {
namespace {
auto field_path(std::string_view path, std::string_view field) -> std::string {
    return path.empty() ? std::string{field} : std::format("{}.{}", path, field);
}

void check_number(Diagnostics& errors,
                  std::string_view path,
                  std::string_view field,
                  bool valid,
                  std::string_view message) {
    if (!valid) {
        errors.add(DiagnosticCode::InvalidNumber, field_path(path, field), message);
    }
}

void check_finite(Diagnostics& errors, std::string_view path, std::string_view field, float value) {
    check_number(errors, path, field, std::isfinite(value), "Expected a finite number");
}

void check_positive(Diagnostics& errors,
                    std::string_view path,
                    std::string_view field,
                    float value) {
    check_number(errors,
                 path,
                 field,
                 PositiveFinite<float>::valid(value),
                 "Expected a finite positive number");
}

void check_nonnegative(Diagnostics& errors,
                       std::string_view path,
                       std::string_view field,
                       float value) {
    check_number(errors,
                 path,
                 field,
                 NonNegativeFinite<float>::valid(value),
                 "Expected a finite nonnegative number");
}

void validate_starfield(starfield::StarfieldSettings const& sky,
                        std::string_view path,
                        Diagnostics& errors) {
    auto const count{sky.generation.star_count};
    check_number(errors,
                 path,
                 "generation.star-count",
                 count >= 1 && count <= 1'000'000,
                 "Expected 1 to 1000000 stars");

    check_positive(errors, path, "star.scale", sky.star.scale);
    check_nonnegative(errors, path, "star.size-multiplier", sky.star.size_multiplier);
    check_finite(errors, path, "star.global-brightness", sky.star.global_brightness);
    check_finite(
        errors, path, "star.colour-variation-strength", sky.star.colour_variation_strength);
    check_finite(errors, path, "star.parallax-strength", sky.star.parallax_strength);

    check_finite(errors, path, "galactic-band.strength", sky.galactic_band.strength);
    auto const width{sky.galactic_band.width_degrees};
    check_number(errors,
                 path,
                 "galactic-band.width-degrees",
                 width > 0.f && width <= 90.f,
                 "Expected a width greater than zero and at most 90 degrees");
    check_finite(errors, path, "stellar-cluster.strength", sky.stellar_cluster.strength);
    check_positive(
        errors, path, "stellar-cluster.width-degrees", sky.stellar_cluster.width_degrees);
    check_finite(errors, path, "dust-lane.strength", sky.dust_lane.strength);
    check_positive(errors, path, "dust-lane.width-degrees", sky.dust_lane.width_degrees);
    check_finite(errors, path, "dust-lane.irregularity", sky.dust_lane.irregularity);

    check_finite(errors, path, "bright-star.fraction", sky.bright_star.fraction);
    check_nonnegative(errors, path, "bright-star.size-multiplier", sky.bright_star.size_multiplier);
    check_finite(
        errors, path, "bright-star.brightness-multiplier", sky.bright_star.brightness_multiplier);
    check_finite(errors, path, "bright-star.shape-strength", sky.bright_star.shape_strength);
    check_finite(errors, path, "twinkle.strength", sky.twinkle.strength);
    check_finite(errors, path, "twinkle.speed", sky.twinkle.speed);

    check_finite(errors, path, "galactic-haze.strength", sky.galactic_haze.strength);
    check_positive(errors, path, "galactic-haze.width-degrees", sky.galactic_haze.width_degrees);
    check_finite(errors, path, "galactic-core.strength", sky.galactic_core.strength);
    check_positive(errors, path, "galactic-core.width-degrees", sky.galactic_core.width_degrees);
    check_finite(errors, path, "nebular-knot.strength", sky.nebular_knot.strength);
    check_positive(errors, path, "nebular-knot.size-degrees", sky.nebular_knot.size_degrees);
}

void validate_space_dust(SpaceDustTuning const& dust, std::string_view path, Diagnostics& errors) {
    check_number(errors,
                 path,
                 "volume-dimensions",
                 is_finite(dust.volume_dimensions),
                 "Expected finite dimensions");
    check_finite(errors, path, "particle-size", dust.particle_size);
    check_finite(errors, path, "brightness", dust.brightness);
    check_finite(errors, path, "minimum-visible-speed", dust.minimum_visible_speed);
    check_finite(errors, path, "full-visible-speed", dust.full_visible_speed);
    check_finite(errors, path, "streak-seconds", dust.streak_seconds);
    check_finite(errors, path, "minimum-motion-pixels", dust.minimum_motion_pixels);
    check_finite(errors, path, "full-motion-pixels", dust.full_motion_pixels);
    check_finite(errors, path, "maximum-streak-pixels", dust.maximum_streak_pixels);
    check_finite(errors, path, "volume-edge-fade-fraction", dust.volume_edge_fade_fraction);
}

void validate_overlay(settings::EntityOverlay const& overlay,
                      std::string_view path,
                      Diagnostics& errors) {
    check_finite(errors, path, "maximum-range", overlay.maximum_range);
    check_number(errors,
                 path,
                 "bar-size-pixels",
                 is_finite(overlay.bar_size_pixels),
                 "Expected a finite size");
    check_number(errors,
                 path,
                 "screen-offset-pixels",
                 is_finite(overlay.screen_offset_pixels),
                 "Expected a finite offset");
    check_finite(errors, path, "minimum-bar-scale", overlay.minimum_bar_scale);
    check_finite(errors, path, "maximum-bar-scale", overlay.maximum_bar_scale);
    check_finite(errors, path, "inset-pixels", overlay.inset_pixels);
    check_finite(errors, path, "maximum-inset-height-ratio", overlay.maximum_inset_height_ratio);

    auto const& target{overlay.soft_target};
    auto const target_path{field_path(path, "soft-target")};
    check_finite(
        errors, target_path, "acquisition-radius-pixels", target.acquisition_radius_pixels);
    check_finite(errors, target_path, "retention-radius-pixels", target.retention_radius_pixels);
    check_finite(errors, target_path, "centre-tie-radius-pixels", target.centre_tie_radius_pixels);
    check_finite(errors, target_path, "switch-improvement-ratio", target.switch_improvement_ratio);
    check_finite(errors,
                 target_path,
                 "range-transition-start-multiplier",
                 target.range_transition_start_multiplier);
    check_finite(errors, target_path, "minimum-radius-pixels", target.minimum_radius_pixels);
    check_finite(errors, target_path, "maximum-radius-pixels", target.maximum_radius_pixels);
    check_finite(errors, target_path, "bounds-padding-pixels", target.bounds_padding_pixels);
    check_finite(errors,
                 target_path,
                 "bracket-start-radius-multiplier",
                 target.bracket_start_radius_multiplier);
    check_finite(errors, target_path, "opacity", target.opacity);
    check_finite(errors, target_path, "pulse-opacity-boost", target.pulse_opacity_boost);
}

void validate_explosion(settings::ExplosionEffect const& effect,
                        std::string_view path,
                        Diagnostics& errors) {
    check_finite(errors, path, "radius", effect.radius);
    check_finite(errors, path, "duration", effect.duration);
    check_positive(errors, path, "outer-wave-multiplier", effect.outer_wave_multiplier);
    check_finite(errors, path, "glare-strength", effect.glare_strength);
    check_positive(errors, path, "inner-size-multiplier", effect.inner_size_multiplier);
    check_positive(errors, path, "inner-expansion-speed", effect.inner_expansion_speed);
    check_number(errors, path, "colour", is_finite(effect.colour), "Expected a finite colour");
    check_finite(errors, path, "intensity", effect.intensity);
}

void validate_presentation(settings::Presentation const& styles,
                           std::string_view path,
                           Diagnostics& errors) {
    check_finite(errors, path, "aiming-cursor.near-distance", styles.aiming_cursor.near_distance);
    check_finite(errors, path, "aiming-cursor.far-distance", styles.aiming_cursor.far_distance);
    check_finite(errors,
                 path,
                 "collision-visualization.line-thickness",
                 styles.collision_visualization.line_thickness);

    auto const& player{styles.player_ship};
    validate_space_dust(player.space_dust, field_path(path, "player-ship.space-dust"), errors);
    validate_explosion(
        player.death_explosion, field_path(path, "player-ship.death-explosion"), errors);
    check_finite(errors,
                 path,
                 "player-ship.boost-effect-colour-intensity",
                 player.boost_effect_colour_intensity);

    validate_explosion(styles.mine_explosion, field_path(path, "mine-explosion"), errors);
    validate_explosion(styles.missile_explosion, field_path(path, "missile-explosion"), errors);
    check_finite(errors,
                 path,
                 "laser-projectiles.min-cull-distance",
                 styles.laser_projectiles.min_cull_distance);
    check_finite(errors,
                 path,
                 "laser-projectiles.max-cull-distance",
                 styles.laser_projectiles.max_cull_distance);

    validate_explosion(
        styles.turrets.death_explosion, field_path(path, "turrets.death-explosion"), errors);
    check_number(errors,
                 path,
                 "turrets.debug-status-text-offset",
                 is_finite(styles.turrets.debug_status_text_offset),
                 "Expected a finite offset");
    validate_explosion(
        styles.fighters.death_explosion, field_path(path, "fighters.death-explosion"), errors);

    auto const& capital{styles.capital_ships};
    check_nonnegative(
        errors, path, "capital-ships.time-between-explosions", capital.time_between_explosions);
    check_nonnegative(
        errors, path, "capital-ships.large-explosion-delay", capital.large_explosion_delay);
    validate_explosion(capital.small_death_explosion,
                       field_path(path, "capital-ships.small-death-explosion"),
                       errors);
    validate_explosion(capital.main_death_explosion,
                       field_path(path, "capital-ships.main-death-explosion"),
                       errors);

    validate_overlay(styles.entity_overlay, field_path(path, "entity-overlay"), errors);
}

void validate_entity_definitions(settings::EntityDefinitions const& definitions,
                                 std::string_view path,
                                 Diagnostics& errors) {
    check_number(errors,
                 path,
                 "turret.fire-point",
                 is_finite(definitions.turret.fire_point),
                 "Expected a finite fire point");
}
}

void validate_configuration(settings::Settings const& settings,
                            std::string_view path,
                            Diagnostics& errors) {
    validate_entity_definitions(
        settings.entity_definitions, field_path(path, "entity-definitions"), errors);
    check_finite(errors, path, "turrets.detection-radius", settings.turrets.detection_radius);

    auto const& points{settings.entity_geometry.fighter_launch_points};
    auto const count{points.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        auto const& point{points[index]};
        if (!is_finite(point.position)) {
            errors.add(
                DiagnosticCode::InvalidNumber,
                field_path(
                    path, std::format("entity-geometry.fighter-launch-points[{}].position", index)),
                "Expected a finite launch position");
        }
        if (!is_finite(point.direction)) {
            errors.add(DiagnosticCode::InvalidNumber,
                       field_path(path,
                                  std::format("entity-geometry.fighter-launch-points[{}].direction",
                                              index)),
                       "Expected a finite launch direction");
        }
    }

    validate_presentation(settings.presentation, field_path(path, "presentation"), errors);
    validate_starfield(settings.starfield, field_path(path, "starfield"), errors);
}

void validate_minefield_radii(std::span<Minefield const> fields,
                              std::string_view path,
                              Diagnostics& errors) {
    auto const count{fields.size()};
    for (std::size_t index{}; index < count; ++index) {
        if (!NonNegativeFinite<float>::valid(fields[index].radius)) {
            errors.add(DiagnosticCode::InvalidNumber,
                       std::format("{}[{}].radius", path, index),
                       "Expected a finite nonnegative minefield radius");
        }
    }
}
}
