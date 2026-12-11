#pragma once

#include "GameFramework/Actor.h"
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>

#include "EnergyBombExperimentActor.generated.h"

USTRUCT()
struct FEnergyBombShowcaseVariant {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Energy Bomb", meta = (Units = "cm"))
    FVector offset{FVector::ZeroVector};

    UPROPERTY(EditAnywhere, Category = "Energy Bomb")
    FEnergyBombSettings settings;

    UPROPERTY(EditAnywhere, Category = "Energy Bomb", meta = (ClampMin = "0", Units = "s"))
    float start_delay{0.f};
};

UCLASS()
class SBXSHADERSEXPERIMENTS_API AEnergyBombExperimentActor : public AActor {
    GENERATED_BODY()

  public:
    AEnergyBombExperimentActor();

    UPROPERTY(EditAnywhere, Category = "Energy Bomb")
    FEnergyBombSettings settings;

    UPROPERTY(EditAnywhere, Category = "Energy Bomb")
    FEnergyBombShowcaseVariant variants[4];

  private:
    void BeginPlay() override;
    void spawn_bomb();
    void spawn_variant(int32 index);

    UPROPERTY(VisibleAnywhere, Category = "Energy Bomb")
    TObjectPtr<UEnergyBombRendererComponent> renderer_;
};
