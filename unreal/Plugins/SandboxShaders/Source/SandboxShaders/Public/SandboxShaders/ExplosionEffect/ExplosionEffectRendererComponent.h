#pragma once

#include "Components/SceneComponent.h"
#include "CoreMinimal.h"

#include "ExplosionEffectRendererComponent.generated.h"

namespace SandboxShaders::ExplosionEffect {
class FRenderer;
}

USTRUCT(BlueprintType)
struct SANDBOXSHADERS_API FExplosionEffectSettings {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Explosion",
              meta = (ClampMin = "0", Units = "cm"))
    float radius{12000.0f};

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Explosion",
              meta = (ClampMin = "0", Units = "s"))
    float duration{2.8f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explosion")
    FLinearColor colour{0.18f, 0.65f, 1.0f, 1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explosion", meta = (ClampMin = "0"))
    float intensity{20.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explosion", meta = (ClampMin = "0"))
    float outer_wave_multiplier{1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explosion", meta = (ClampMin = "0"))
    float glare_strength{0.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explosion", meta = (ClampMin = "0.001"))
    float inner_size_multiplier{1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explosion", meta = (ClampMin = "0.001"))
    float inner_expansion_speed{1.0f};
};

struct FExplosionEffectSpawn {
    FVector3f centre;
    FExplosionEffectSettings settings;
};

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class SANDBOXSHADERS_API UExplosionEffectRendererComponent final : public USceneComponent {
    GENERATED_BODY()
  public:
    UFUNCTION(BlueprintCallable, Category = "Explosion")
    void spawn_explosion(FVector const& world_location, FExplosionEffectSettings const& settings);
    void spawn_explosions(TConstArrayView<FVector3f> centres,
                          FExplosionEffectSettings const& settings);
    void spawn_explosions(TConstArrayView<FExplosionEffectSpawn> spawns);
    void clear_explosions();
    void OnRegister() override;
    void OnUnregister() override;

    void SendRenderDynamicData_Concurrent() override;
  private:
    TArray<FExplosionEffectSpawn> pending_;
    TSharedPtr<SandboxShaders::ExplosionEffect::FRenderer, ESPMode::ThreadSafe> renderer_;
};
