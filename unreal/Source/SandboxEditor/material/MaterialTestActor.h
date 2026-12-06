#pragma once

#include <GameFramework/Actor.h>
#include <Math/Color.h>

#include "MaterialTestActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

UENUM()
enum class EMaterialTestValueType : uint8 { Scalar, RGB, RGBA };

USTRUCT()
struct FMaterialTestChannel {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere,
              Category = "Channel",
              meta = (ClampMin = "0", DisplayName = "Start Index"))
    int32 start_index{};

    UPROPERTY(EditAnywhere, Category = "Channel", meta = (DisplayName = "Type"))
    EMaterialTestValueType value_type{EMaterialTestValueType::Scalar};

    UPROPERTY(EditAnywhere,
              Category = "Channel",
              meta = (EditCondition = "value_type == EMaterialTestValueType::Scalar",
                      EditConditionHides))
    float scalar{};

    UPROPERTY(EditAnywhere,
              Category = "Channel",
              meta = (EditCondition = "value_type != EMaterialTestValueType::Scalar",
                      EditConditionHides))
    FLinearColor colour{FLinearColor::White};
};

UCLASS(NotBlueprintable,
       meta = (DisplayName = "Material Test Actor",
               PrioritizeCategories = "Preview Parameters Channels"))
class AMaterialTestActor : public AActor {
    GENERATED_BODY()

  public:
    AMaterialTestActor();

  private:
    void OnConstruction(FTransform const& transform) override;
    void PostRegisterAllComponents() override;
    void refresh_preview();

    UPROPERTY(EditAnywhere, Category = "Preview")
    TObjectPtr<UStaticMesh> mesh;

    UPROPERTY(EditAnywhere,
              Category = "Preview",
              meta = (ClampMin = "0", DisplayName = "Material Slot"))
    int32 material_slot{};

    UPROPERTY(EditAnywhere, Category = "Preview", meta = (DisplayName = "Material Override"))
    TObjectPtr<UMaterialInterface> material_override;

    UPROPERTY(EditAnywhere, Category = "Parameters", meta = (DisplayName = "Named Scalars"))
    TMap<FName, float> named_scalars;

    UPROPERTY(EditAnywhere, Category = "Parameters", meta = (DisplayName = "Named Colours"))
    TMap<FName, FLinearColor> named_colours;

    UPROPERTY(EditAnywhere,
              Category = "Channels",
              meta = (DisplayName = "Custom Primitive Data",
                      TitleProperty = "start_index",
                      ToolTip = "Zero-based floats. Later entries win overlaps."))
    TArray<FMaterialTestChannel> primitive_channels;

    UPROPERTY(EditAnywhere,
              Category = "Channels",
              meta = (DisplayName = "Per-Instance Custom Data",
                      TitleProperty = "start_index",
                      ToolTip = "PerInstanceCustomData on instance 0. Later entries win overlaps."))
    TArray<FMaterialTestChannel> instance_channels;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> preview_;
};
