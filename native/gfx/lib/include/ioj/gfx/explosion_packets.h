#pragma once

#include <ioj/gfx/explosion_style_index.h>
#include <ioj/math_types.h>
#include <ioj/settings/explosion_effect.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace ioj {
struct ExplosionSpawn {
    Vector3f centre;
    ExplosionStyleIndex configuration;
};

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

static_assert(sizeof(ExplosionSpawn) == 16 && std::is_trivially_copyable_v<ExplosionSpawn>);
static_assert(sizeof(ExplosionConfiguration) == 48 &&
              std::is_trivially_copyable_v<ExplosionConfiguration>);

static_assert(offsetof(ExplosionConfiguration, colour) == 16);
static_assert(offsetof(ExplosionConfiguration, glare_strength) == 32);

struct ExplosionSpawnRange {
    std::size_t end;
    float spawn_time;
};

struct ExplosionFrameView {
    float simulation_time{};
    std::span<ExplosionSpawn const> spawns{};
    std::span<ExplosionSpawnRange const> ranges{};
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
