#pragma once

#include "SandboxShaders/GpuStarfield/GpuStarfieldComponent.h"

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/NoExportTypes.h"

#include "GpuStarfieldActor.generated.h"

struct FPropertyChangedEvent;

namespace ioj {
UCLASS(Blueprintable)
class SANDBOXSHADERS_API AGpuStarfieldActor : public AActor {
    GENERATED_BODY()
  public:
    AGpuStarfieldActor();

    void set_starfield_settings(starfield::Settings const& settings);

#if WITH_EDITOR
    void PostRegisterAllComponents() override;
    void PostEditChangeProperty(FPropertyChangedEvent& event) override;
    UFUNCTION(CallInEditor, BlueprintCallable, Category = "GPU Starfield")
    void load_preview_settings();
#endif

    UPROPERTY(EditAnywhere, Category = "GPU Starfield", meta = (FilePathFilter = "scm"))
    FFilePath settings_file{TEXT("LevelScripts/Settings/level-defaults.scm")};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GPU Starfield")
    FGpuStarfieldColours colours;
  protected:
    UPROPERTY(VisibleAnywhere, Category = "GPU Starfield")
    TObjectPtr<UGpuStarfieldComponent> starfield_component_;
};

} // namespace ioj
