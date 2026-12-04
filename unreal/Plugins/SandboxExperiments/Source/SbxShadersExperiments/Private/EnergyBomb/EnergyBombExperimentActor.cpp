#include "SbxShadersExperiments/EnergyBomb/EnergyBombExperimentActor.h"

#include "TimerManager.h"

AEnergyBombExperimentActor::AEnergyBombExperimentActor() {
    renderer_ = CreateDefaultSubobject<UEnergyBombRendererComponent>(TEXT("EnergyBombRenderer"));
    SetRootComponent(renderer_);
}

void AEnergyBombExperimentActor::BeginPlay() {
    Super::BeginPlay();
    spawn_bomb();

    FTimerHandle timer;
    GetWorldTimerManager().SetTimer(timer, this, &AEnergyBombExperimentActor::spawn_bomb, 2.f, true);
}

void AEnergyBombExperimentActor::spawn_bomb() {
    renderer_->spawn_bomb(GetActorLocation(), settings);
}
