#pragma once

#include <ioj/gfx/explosion_configuration.h>
#include <ioj/gfx/explosion_frame_view.h>

#include "Components/SceneComponent.h"
#include "CoreMinimal.h"

#include <span>

#include "ExplosionEffectRendererComponent.generated.h"

namespace SandboxShaders::ExplosionEffect {
class FRenderer;
}

USTRUCT(BlueprintType)
struct SANDBOXSHADERS_API FExplosionEffectSettings {
    GENERATED_BODY()

    bool operator==(FExplosionEffectSettings const&) const = default;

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

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class SANDBOXSHADERS_API UExplosionEffectRendererComponent final : public USceneComponent {
    GENERATED_BODY()
  public:
    void submit(std::span<ioj::ExplosionConfiguration const> configurations,
                ioj::ExplosionFrameView frame);
    void clear_explosions();
    void OnRegister() override;
    void OnUnregister() override;

  private:
    TSharedPtr<SandboxShaders::ExplosionEffect::FRenderer, ESPMode::ThreadSafe> renderer_;
};
