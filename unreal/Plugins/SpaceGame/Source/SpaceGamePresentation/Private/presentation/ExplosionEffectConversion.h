#pragma once

#include <ioj/settings/explosion_effect.h>

#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>

namespace ioj {
inline auto to_unreal(settings::ExplosionEffect const& effect) -> FExplosionEffectSettings {
    return {
        .radius = effect.radius,
        .duration = effect.duration,
        .colour = FLinearColor{effect.colour.x(), effect.colour.y(), effect.colour.z()},
        .intensity = effect.intensity,
        .outer_wave_multiplier = effect.outer_wave_multiplier,
        .glare_strength = effect.glare_strength,
        .inner_size_multiplier = effect.inner_size_multiplier,
        .inner_expansion_speed = effect.inner_expansion_speed,
    };
}
} // namespace ioj
