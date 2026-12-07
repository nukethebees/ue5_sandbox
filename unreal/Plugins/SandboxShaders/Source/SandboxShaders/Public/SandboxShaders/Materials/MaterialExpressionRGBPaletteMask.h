#pragma once

#include <Materials/MaterialExpression.h>

#include "MaterialExpressionRGBPaletteMask.generated.h"

UCLASS(collapsecategories, meta = (DisplayName = "RGB Palette Mask"))
class SANDBOXSHADERS_API UMaterialExpressionRGBPaletteMask final : public UMaterialExpression {
    GENERATED_BODY()

  public:
    UMaterialExpressionRGBPaletteMask();

#if WITH_EDITOR
    int32 Compile(FMaterialCompiler* compiler, int32 output_index) override;
    EMaterialValueType GetInputValueType(int32 input_index) override;
    EMaterialValueType GetOutputValueType(int32 output_index) override;
    void GetCaption(TArray<FString>& captions) const override;
#endif

    // Each RGB component of the setting inputs corresponds to one mask channel.
    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput MaskRGB;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput BaseSurface;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Colour1;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Colour2;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Colour3;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput PaletteSlots;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Intensities;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Compensations;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Metallic;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Roughness;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput Specular;

    UPROPERTY(meta = (RequiredInput = "false"))
    FExpressionInput OpacityMask;
};
