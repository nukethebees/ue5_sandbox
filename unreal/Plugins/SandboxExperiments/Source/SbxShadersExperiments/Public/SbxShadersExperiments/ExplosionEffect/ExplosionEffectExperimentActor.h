#pragma once

#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>

#include "GameFramework/Actor.h"

#include "ExplosionEffectExperimentActor.generated.h"

USTRUCT()
struct FExplosionEffectShowcaseVariant {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Explosion", meta = (Units = "cm"))
    FVector offset{FVector::ZeroVector};

    UPROPERTY(EditAnywhere, Category = "Explosion")
    FExplosionEffectSettings settings;

    UPROPERTY(EditAnywhere, Category = "Explosion", meta = (ClampMin = "0", Units = "s"))
    float start_delay{0.f};
};

UCLASS()
class SBXSHADERSEXPERIMENTS_API AExplosionEffectExperimentActor : public AActor {
    GENERATED_BODY()

  public:
    AExplosionEffectExperimentActor();

    UPROPERTY(EditAnywhere, Category = "Explosion")
    FExplosionEffectSettings settings;

    UPROPERTY(EditAnywhere, Category = "Explosion")
    FExplosionEffectShowcaseVariant variants[4];

  private:
    void BeginPlay() override;
    void spawn_explosion();
    void spawn_variant(int32 index);

    UPROPERTY(VisibleAnywhere, Category = "Explosion")
    TObjectPtr<UExplosionEffectRendererComponent> renderer_;
};
