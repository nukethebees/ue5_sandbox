#include "SbxShadersExperiments/EnergyBomb/EnergyBombExperimentActor.h"

#include "TimerManager.h"

AEnergyBombExperimentActor::AEnergyBombExperimentActor() {
    renderer_ = CreateDefaultSubobject<UEnergyBombRendererComponent>(TEXT("EnergyBombRenderer"));
    SetRootComponent(renderer_);

    variants[0] = {{0.f, -17200.f, 6400.f}, {3600.f, 1.7f, {1.f, 0.30f, 0.04f}, 32.f}, 0.45f};
    variants[1] = {{0.f, 17200.f, 6400.f}, {4600.f, 3.2f, {0.15f, 0.8f, 1.f}, 12.f}, 1.15f};
    variants[2] = {{0.f, -17200.f, -6400.f}, {5500.f, 2.9f, {0.65f, 0.12f, 1.f}, 24.f}, 1.95f};
    variants[3] = {{0.f, 17200.f, -6400.f}, {3000.f, 2.0f, {0.25f, 1.f, 0.48f}, 16.f}, 2.75f};
}

void AEnergyBombExperimentActor::BeginPlay() {
    Super::BeginPlay();
    spawn_bomb();

    FTimerHandle timer;
    auto& timers = GetWorldTimerManager();
    constexpr float loop_seconds{3.8f};
    timers.SetTimer(timer, this, &AEnergyBombExperimentActor::spawn_bomb, loop_seconds, true);

    for (int32 index{}; index < UE_ARRAY_COUNT(variants); ++index) {
        FTimerHandle variant_timer;
        auto const spawn = FTimerDelegate::CreateUObject(this, &AEnergyBombExperimentActor::spawn_variant, index);
        timers.SetTimer(variant_timer, spawn, loop_seconds, true, variants[index].start_delay);
    }
}

void AEnergyBombExperimentActor::spawn_bomb() {
    renderer_->spawn_bomb(GetActorLocation(), settings);
}

void AEnergyBombExperimentActor::spawn_variant(int32 index) {
    auto const& variant = variants[index];
    renderer_->spawn_bomb(GetActorTransform().TransformPosition(variant.offset), variant.settings);
}
