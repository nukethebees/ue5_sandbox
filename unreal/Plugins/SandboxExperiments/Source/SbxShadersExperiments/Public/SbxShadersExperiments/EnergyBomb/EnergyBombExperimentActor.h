#pragma once

#include "GameFramework/Actor.h"
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>

#include "EnergyBombExperimentActor.generated.h"

UCLASS()
class SBXSHADERSEXPERIMENTS_API AEnergyBombExperimentActor : public AActor {
    GENERATED_BODY()

  public:
    AEnergyBombExperimentActor();

    UPROPERTY(EditAnywhere, Category = "Energy Bomb")
    FEnergyBombSettings settings;

  private:
    void BeginPlay() override;
    void spawn_bomb();

    UPROPERTY(VisibleAnywhere, Category = "Energy Bomb")
    TObjectPtr<UEnergyBombRendererComponent> renderer_;
};
