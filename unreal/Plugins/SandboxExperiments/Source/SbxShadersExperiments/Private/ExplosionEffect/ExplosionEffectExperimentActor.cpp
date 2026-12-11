#include "SbxShadersExperiments/ExplosionEffect/ExplosionEffectExperimentActor.h"

namespace sbx::explosion_showcase {
auto to_native(FExplosionEffectSettings const& effect) -> ioj::settings::ExplosionEffect {
    return {.radius = effect.radius,
            .duration = effect.duration,
            .outer_wave_multiplier = effect.outer_wave_multiplier,
            .glare_strength = effect.glare_strength,
            .inner_size_multiplier = effect.inner_size_multiplier,
            .inner_expansion_speed = effect.inner_expansion_speed,
            .colour = {effect.colour.R, effect.colour.G, effect.colour.B},
            .intensity = effect.intensity};
}
}

AExplosionEffectExperimentActor::AExplosionEffectExperimentActor() {
    PrimaryActorTick.bCanEverTick = true;
    renderer_ =
        CreateDefaultSubobject<UExplosionEffectRendererComponent>(TEXT("ExplosionEffectRenderer"));
    SetRootComponent(renderer_);

    variants[0] = {{0.f, -17200.f, 6400.f}, {3600.f, 1.7f, {1.f, 0.30f, 0.04f}, 32.f}, 0.45f};
    variants[1] = {{0.f, 17200.f, 6400.f}, {4600.f, 3.2f, {0.15f, 0.8f, 1.f}, 12.f}, 1.15f};
    variants[2] = {{0.f, -17200.f, -6400.f}, {5500.f, 2.9f, {0.65f, 0.12f, 1.f}, 24.f}, 1.95f};
    variants[3] = {{0.f, 17200.f, -6400.f}, {3000.f, 2.0f, {0.25f, 1.f, 0.48f}, 16.f}, 2.75f};
}

void AExplosionEffectExperimentActor::BeginPlay() {
    Super::BeginPlay();
    using sbx::explosion_showcase::to_native;
    auto const transform{GetActorTransform()};
    showcase_.configure(0, ioj::Vector3f{transform.GetLocation()}, to_native(settings), 0.f);

    for (std::size_t index{}; index < UE_ARRAY_COUNT(variants); ++index) {
        auto const& variant{variants[index]};
        showcase_.configure(index + 1,
                            ioj::Vector3f{transform.TransformPosition(variant.offset)},
                            to_native(variant.settings),
                            variant.start_delay);
    }

    renderer_->submit(showcase_.configuration_view(), showcase_.advance(0.f));
}

void AExplosionEffectExperimentActor::Tick(float seconds) {
    Super::Tick(seconds);
    renderer_->submit({}, showcase_.advance(seconds));
}
