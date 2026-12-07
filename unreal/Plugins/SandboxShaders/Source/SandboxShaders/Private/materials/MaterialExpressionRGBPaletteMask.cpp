#include "SandboxShaders/Materials/MaterialExpressionRGBPaletteMask.h"

#if WITH_EDITOR
#include <MaterialCompiler.h>
#endif

UMaterialExpressionRGBPaletteMask::UMaterialExpressionRGBPaletteMask() {
#if WITH_EDITORONLY_DATA
    MenuCategories.Add(FText::FromString(TEXT("Sandbox")));
    bShowOutputNameOnPin = true;
    Outputs.Reset();
    for (auto name : {TEXT("Base Colour"),
                      TEXT("Emissive"),
                      TEXT("Metallic"),
                      TEXT("Roughness"),
                      TEXT("Specular"),
                      TEXT("Opacity Mask")}) {
        Outputs.Emplace(name);
    }
#endif
}

#if WITH_EDITOR
void UMaterialExpressionRGBPaletteMask::GetCaption(TArray<FString>& captions) const {
    captions.Add(TEXT("RGB Palette Mask"));
}

EMaterialValueType UMaterialExpressionRGBPaletteMask::GetInputValueType(int32) {
    return MCT_Float3;
}

EMaterialValueType UMaterialExpressionRGBPaletteMask::GetOutputValueType(int32 output_index) {
    return output_index < 2 ? MCT_Float3 : MCT_Float1;
}

int32 UMaterialExpressionRGBPaletteMask::Compile(FMaterialCompiler* compiler, int32 output_index) {
    auto const input = [&](FExpressionInput& pin, float r, float g, float b) {
        return pin.GetTracedInput().Expression
                 ? compiler->ForceCast(pin.Compile(compiler), MCT_Float3)
                 : compiler->Constant3(r, g, b);
    };
    auto const component = [&](int32 rgb, int32 i) {
        return compiler->ComponentMask(rgb, i == 0, i == 1, i == 2, false);
    };
    auto const mask{compiler->Saturate(input(MaskRGB, 0, 0, 0))};
    auto const r{component(mask, 0)};
    auto const g{component(mask, 1)};
    auto const b{component(mask, 2)};
    auto const one{compiler->Constant(1)};
    // Preserve fractional coverage. Equal mask values favour red, then green.
    auto const red_wins{compiler->Step(compiler->Max(g, b), r)};
    auto const green_wins{compiler->Mul(compiler->Sub(one, red_wins), compiler->Step(b, g))};
    auto const blue_wins{compiler->Sub(compiler->Sub(one, red_wins), green_wins)};
    int32 const weights[]{
        compiler->Mul(r, red_wins), compiler->Mul(g, green_wins), compiler->Mul(b, blue_wins)};
    auto const uncovered{compiler->Sub(one, compiler->Max(r, compiler->Max(g, b)))};

    if (output_index >= 2) {
        FExpressionInput* const surfaces[]{&Metallic, &Roughness, &Specular, &OpacityMask};
        constexpr float neutral[]{0.f, 0.5f, 0.5f, 1.f};
        auto const index{output_index - 2};
        check(index < UE_ARRAY_COUNT(surfaces));
        auto const base{neutral[index]};
        auto const values{input(*surfaces[index], base, base, base)};
        auto const rgb_weights{
            compiler->AppendVector(compiler->AppendVector(weights[0], weights[1]), weights[2])};
        return compiler->Add(compiler->Dot(rgb_weights, values),
                             compiler->Mul(uncovered, compiler->Constant(base)));
    }

    auto const first{input(Colour1, 1, 1, 1)};
    auto const second{input(Colour2, 1, 1, 1)};
    auto const third{input(Colour3, 1, 1, 1)};
    auto const slots{input(PaletteSlots, 0, 1, 2)};
    bool const emissive{output_index == 1};
    auto const intensities{emissive ? input(Intensities, 0, 0, 0) : INDEX_NONE};
    auto const compensations{emissive ? compiler->Saturate(input(Compensations, 1, 1, 1))
                                      : INDEX_NONE};
    auto result{emissive ? compiler->Constant3(0, 0, 0)
                         : compiler->Mul(uncovered, input(BaseSurface, 0.18f, 0.18f, 0.18f))};
    for (int32 i{}; i < 3; ++i) {
        auto const slot{component(slots, i)};
        auto const upper{
            compiler->Lerp(second, third, compiler->Step(compiler->Constant(1.5f), slot))};
        auto colour{compiler->Lerp(first, upper, compiler->Step(compiler->Constant(0.5f), slot))};
        if (emissive) {
            auto const luminance{
                compiler->Dot(colour, compiler->Constant3(0.2126f, 0.7152f, 0.0722f))};
            auto const divisor{
                compiler->Power(compiler->Max(luminance, compiler->Constant(0.0001f)),
                                component(compensations, i))};
            colour = compiler->Mul(colour, compiler->Div(component(intensities, i), divisor));
        }

        result = compiler->Add(result, compiler->Mul(weights[i], colour));
    }

    return result;
}
#endif
