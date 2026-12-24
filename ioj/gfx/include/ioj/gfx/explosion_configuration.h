#pragma once

#include <ioj/math_types.h>
#include <ioj/settings/explosion_effect.h>

namespace ioj {
struct ExplosionConfiguration {
    auto operator==(ExplosionConfiguration const&) const -> bool = default;

    float inner_radius;
    float outer_radius;
    float duration;
    float intensity;
    Vector3f colour;
    float inner_expansion_speed;
    float glare_strength;
    float radius;
    float padding[2];
};

inline auto is_explosion_enabled(settings::ExplosionEffect const& effect) -> bool {
    return effect.duration > 0.f && effect.radius > 0.f && effect.intensity > 0.f;
}

inline auto pack_explosion_configuration(settings::ExplosionEffect const& effect)
    -> ExplosionConfiguration {
    return {effect.radius * effect.inner_size_multiplier,
            effect.radius * effect.outer_wave_multiplier,
            effect.duration,
            effect.intensity,
            effect.colour,
            effect.inner_expansion_speed,
            effect.glare_strength,
            effect.radius,
            {}};
}
}
