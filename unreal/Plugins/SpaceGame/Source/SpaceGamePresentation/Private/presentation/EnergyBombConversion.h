#pragma once

#include <ioj/settings/energy_bomb.h>

#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>

namespace ioj {
inline auto to_unreal(settings::EnergyBomb const& bomb) -> FEnergyBombSettings {
    return {
        .radius = bomb.radius,
        .duration = bomb.duration,
        .colour = FLinearColor{static_cast<float>(bomb.colour.x()),
                               static_cast<float>(bomb.colour.y()),
                               static_cast<float>(bomb.colour.z())},
        .intensity = bomb.intensity,
        .outer_wave_multiplier = bomb.outer_wave_multiplier,
        .glare_strength = bomb.glare_strength,
        .inner_size_multiplier = bomb.inner_size_multiplier,
        .inner_expansion_speed = bomb.inner_expansion_speed,
    };
}
} // namespace ioj
