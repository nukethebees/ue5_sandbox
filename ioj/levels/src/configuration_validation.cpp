#include <ioj/levels/configuration_validation.h>

#include <ioj/constrained_numbers.h>
#include <ioj/gfx/starfield_settings.h>
#include <ioj/require.h>
#include <ioj/settings/entity_definitions.h>
#include <ioj/settings/entity_overlay.h>
#include <ioj/settings/explosion_effect.h>
#include <ioj/settings/presentation.h>
#include <ioj/settings/space_dust.h>
#include <ioj/vector_value_math.h>

#include <cmath>
#include <cstddef>

namespace ioj::levels {
namespace {
void validate_starfield(starfield::StarfieldSettings const& sky) {
    auto const count{sky.generation.star_count};
    require(count >= 1 && count <= 1'000'000, "Expected 1 to 1000000 stars");

    require(PositiveFinite<float>::valid(sky.star.scale), "Expected a finite positive number");
    require(NonNegativeFinite<float>::valid(sky.star.size_multiplier),
            "Expected a finite nonnegative number");
    require(std::isfinite(sky.star.global_brightness), "Expected a finite number");
    require(std::isfinite(sky.star.colour_variation_strength), "Expected a finite number");
    require(std::isfinite(sky.star.parallax_strength), "Expected a finite number");

    require(std::isfinite(sky.galactic_band.strength), "Expected a finite number");
    auto const width{sky.galactic_band.width_degrees};
    require(width > 0.f && width <= 90.f,
            "Expected a width greater than zero and at most 90 degrees");
    require(std::isfinite(sky.stellar_cluster.strength), "Expected a finite number");
    require(PositiveFinite<float>::valid(sky.stellar_cluster.width_degrees),
            "Expected a finite positive number");
    require(std::isfinite(sky.dust_lane.strength), "Expected a finite number");
    require(PositiveFinite<float>::valid(sky.dust_lane.width_degrees),
            "Expected a finite positive number");
    require(std::isfinite(sky.dust_lane.irregularity), "Expected a finite number");

    require(std::isfinite(sky.bright_star.fraction), "Expected a finite number");
    require(NonNegativeFinite<float>::valid(sky.bright_star.size_multiplier),
            "Expected a finite nonnegative number");
    require(std::isfinite(sky.bright_star.brightness_multiplier), "Expected a finite number");
    require(std::isfinite(sky.bright_star.shape_strength), "Expected a finite number");
    require(std::isfinite(sky.twinkle.strength), "Expected a finite number");
    require(std::isfinite(sky.twinkle.speed), "Expected a finite number");

    require(std::isfinite(sky.galactic_haze.strength), "Expected a finite number");
    require(PositiveFinite<float>::valid(sky.galactic_haze.width_degrees),
            "Expected a finite positive number");
    require(std::isfinite(sky.galactic_core.strength), "Expected a finite number");
    require(PositiveFinite<float>::valid(sky.galactic_core.width_degrees),
            "Expected a finite positive number");
    require(std::isfinite(sky.nebular_knot.strength), "Expected a finite number");
    require(PositiveFinite<float>::valid(sky.nebular_knot.size_degrees),
            "Expected a finite positive number");
}

void validate_space_dust(SpaceDustTuning const& dust) {
    require(is_finite(dust.volume_dimensions), "Expected finite dimensions");
    require(std::isfinite(dust.particle_size), "Expected a finite number");
    require(std::isfinite(dust.brightness), "Expected a finite number");
    require(std::isfinite(dust.minimum_visible_speed), "Expected a finite number");
    require(std::isfinite(dust.full_visible_speed), "Expected a finite number");
    require(std::isfinite(dust.streak_seconds), "Expected a finite number");
    require(std::isfinite(dust.minimum_motion_pixels), "Expected a finite number");
    require(std::isfinite(dust.full_motion_pixels), "Expected a finite number");
    require(std::isfinite(dust.maximum_streak_pixels), "Expected a finite number");
    require(std::isfinite(dust.volume_edge_fade_fraction), "Expected a finite number");
}

void validate_overlay(settings::EntityOverlay const& overlay) {
    require(std::isfinite(overlay.maximum_range), "Expected a finite number");
    require(is_finite(overlay.bar_size_pixels), "Expected a finite size");
    require(is_finite(overlay.screen_offset_pixels), "Expected a finite offset");
    require(std::isfinite(overlay.minimum_bar_scale), "Expected a finite number");
    require(std::isfinite(overlay.maximum_bar_scale), "Expected a finite number");
    require(std::isfinite(overlay.inset_pixels), "Expected a finite number");
    require(std::isfinite(overlay.maximum_inset_height_ratio), "Expected a finite number");

    auto const& target{overlay.soft_target};
    require(std::isfinite(target.acquisition_radius_pixels), "Expected a finite number");
    require(std::isfinite(target.retention_radius_pixels), "Expected a finite number");
    require(std::isfinite(target.centre_tie_radius_pixels), "Expected a finite number");
    require(std::isfinite(target.switch_improvement_ratio), "Expected a finite number");
    require(std::isfinite(target.range_transition_start_multiplier), "Expected a finite number");
    require(std::isfinite(target.minimum_radius_pixels), "Expected a finite number");
    require(std::isfinite(target.maximum_radius_pixels), "Expected a finite number");
    require(std::isfinite(target.bounds_padding_pixels), "Expected a finite number");
    require(std::isfinite(target.bracket_start_radius_multiplier), "Expected a finite number");
    require(std::isfinite(target.opacity), "Expected a finite number");
    require(std::isfinite(target.pulse_opacity_boost), "Expected a finite number");
}

void validate_explosion(settings::ExplosionEffect const& effect) {
    require(std::isfinite(effect.radius), "Expected a finite number");
    require(std::isfinite(effect.duration), "Expected a finite number");
    require(PositiveFinite<float>::valid(effect.outer_wave_multiplier),
            "Expected a finite positive number");
    require(std::isfinite(effect.glare_strength), "Expected a finite number");
    require(PositiveFinite<float>::valid(effect.inner_size_multiplier),
            "Expected a finite positive number");
    require(PositiveFinite<float>::valid(effect.inner_expansion_speed),
            "Expected a finite positive number");
    require(is_finite(effect.colour), "Expected a finite colour");
    require(std::isfinite(effect.intensity), "Expected a finite number");
}

void validate_presentation(settings::Presentation const& styles) {
    require(std::isfinite(styles.aiming_cursor.near_distance), "Expected a finite number");
    require(std::isfinite(styles.aiming_cursor.far_distance), "Expected a finite number");
    require(std::isfinite(styles.collision_visualization.line_thickness),
            "Expected a finite number");

    auto const& player{styles.player_ship};
    validate_space_dust(player.space_dust);
    validate_explosion(player.death_explosion);
    require(std::isfinite(player.boost_effect_colour_intensity), "Expected a finite number");

    validate_explosion(styles.mine_explosion);
    validate_explosion(styles.missile_explosion);
    require(std::isfinite(styles.laser_projectiles.min_cull_distance), "Expected a finite number");
    require(std::isfinite(styles.laser_projectiles.max_cull_distance), "Expected a finite number");

    validate_explosion(styles.turrets.death_explosion);
    require(is_finite(styles.turrets.debug_status_text_offset), "Expected a finite offset");
    validate_explosion(styles.fighters.death_explosion);

    auto const& capital{styles.capital_ships};
    require(NonNegativeFinite<float>::valid(capital.time_between_explosions),
            "Expected a finite nonnegative number");
    require(NonNegativeFinite<float>::valid(capital.large_explosion_delay),
            "Expected a finite nonnegative number");
    validate_explosion(capital.small_death_explosion);
    validate_explosion(capital.main_death_explosion);

    validate_overlay(styles.entity_overlay);
}

void validate_entity_definitions(settings::EntityDefinitions const& definitions) {
    require(is_finite(definitions.turret.fire_point), "Expected a finite fire point");
}
}

void validate_configuration(settings::Settings const& settings) {
    validate_entity_definitions(settings.entity_definitions);
    require(std::isfinite(settings.turrets.detection_radius), "Expected a finite number");

    auto const& points{settings.entity_geometry.fighter_launch_points};
    for (auto const& point : points) {
        require(is_finite(point.position), "Expected a finite launch position");
        require(is_finite(point.direction), "Expected a finite launch direction");
    }
    validate_presentation(settings.presentation);
    validate_starfield(settings.starfield);
}

void validate_minefield_radii(std::span<Minefield const> fields) {
    for (auto const& field : fields) {
        require(NonNegativeFinite<float>::valid(field.radius),
                "Expected a finite nonnegative minefield radius");
    }
}
}
