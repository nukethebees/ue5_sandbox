#include "SandboxEditor/Commandlets/CreatePaletteMaskCommandlet.h"

#include "SandboxShaders/Materials/MaterialExpressionRGBPaletteMask.h"

#include <AssetRegistry/AssetRegistryModule.h>
#include <Containers/StaticArray.h>
#include <Engine/Texture2D.h>
#include <Kismet2/EnumEditorUtils.h>
#include <MaterialEditingLibrary.h>
#include <Materials/Material.h>
#include <Materials/MaterialExpressionAppendVector.h>
#include <Materials/MaterialExpressionConstant.h>
#include <Materials/MaterialExpressionFunctionInput.h>
#include <Materials/MaterialExpressionFunctionOutput.h>
#include <Materials/MaterialExpressionMaterialFunctionCall.h>
#include <Materials/MaterialExpressionPerInstanceCustomData.h>
#include <Materials/MaterialExpressionScalarParameter.h>
#include <Materials/MaterialExpressionStaticSwitchParameter.h>
#include <Materials/MaterialExpressionTextureSampleParameter2D.h>
#include <Materials/MaterialExpressionVectorParameter.h>
#include <Materials/MaterialFunction.h>
#include <Materials/MaterialInstanceConstant.h>
#include <MaterialShared.h>
#include <Misc/PackageName.h>
#include <UObject/SavePackage.h>

#include <initializer_list>

namespace ioj::palette_mask {
using Library = UMaterialEditingLibrary;
using Expr = UMaterialExpression;

FString package_name(TCHAR const* name) {
    return FString(TEXT("/SpaceGame/Materials/PaletteMask/")) + name;
}

template <typename T>
T* asset(TCHAR const* name) {
    return NewObject<T>(CreatePackage(*package_name(name)), name, RF_Public | RF_Standalone);
}

bool save(UObject& object) {
    FAssetRegistryModule::AssetCreated(&object);
    auto* package{object.GetOutermost()};
    package->MarkPackageDirty();
    FSavePackageArgs args{};
    args.TopLevelFlags = RF_Public | RF_Standalone;
    auto const file{FPackageName::LongPackageNameToFilename(
        package->GetName(), FPackageName::GetAssetPackageExtension())};
    return UPackage::SavePackage(package, &object, *file, args);
}

template <typename T>
T* node(UMaterialFunction& function) {
    return CastChecked<T>(Library::CreateMaterialExpressionInFunction(&function, T::StaticClass()));
}

template <typename T>
T* parameter(UMaterialFunction& function,
             FString const& name,
             FString const& group,
             int32 priority) {
    auto* result{node<T>(function)};
    result->ParameterName = *name;
    result->Group = *group;
    result->SortPriority = priority;
    return result;
}

struct Region {
    Expr* slot{};
    Expr* intensity{};
    Expr* compensation{};
    Expr* metallic{};
    Expr* roughness{};
    Expr* specular{};
    Expr* opacity{};
};

using Palette = TStaticArray<Expr*, 3>;

Palette make_palette(UMaterialFunction& function) {
    Palette palette{};
    for (int32 i{}; i < 3; ++i) {
        auto const name{FString::Printf(TEXT("Colour %d"), i + 1)};
        auto* picker{
            parameter<UMaterialExpressionVectorParameter>(function, name, TEXT("Palette"), 2 * i)};
        picker->DefaultValue = FLinearColor::White;
        auto* mesh{node<UMaterialExpressionPerInstanceCustomData3Vector>(function)};
        mesh->DataIndex = 3 * i;
        mesh->DefaultValue.Connect(0, picker);
        auto* source{parameter<UMaterialExpressionStaticSwitchParameter>(
            function, name + TEXT(" Use Mesh RGB"), TEXT("Palette"), 2 * i + 1)};
        source->Desc =
            FString::Printf(TEXT("Read mesh instance floats %d to %d."), 3 * i, 3 * i + 2);
        source->A.Connect(0, mesh);
        source->B.Connect(0, picker);
        palette[i] = source;
    }
    return palette;
}

Region
    make_region(UMaterialFunction& function, FString const& channel, int32 index, UEnum& choices) {
    FString const group{TEXT("Region ") + channel};
    auto const scalar{[&](TCHAR const* label, float value, int32 order) {
        auto* result{parameter<UMaterialExpressionScalarParameter>(
            function, channel + TEXT(" ") + label, group, order)};
        result->DefaultValue = value;
        result->SliderMax = 1.f;
        return result;
    }};
    auto* selector{scalar(TEXT("Palette Colour"), index, 0)};
    selector->ControlType = EMaterialScalarParameterControlType::Enumeration;
    selector->Enumeration = &choices;
    Region region{};
    region.slot = selector;
    region.metallic = scalar(TEXT("Metallic"), 0.f, 1);
    region.roughness = scalar(TEXT("Roughness"), 0.5f, 2);
    region.specular = scalar(TEXT("Specular"), 0.5f, 3);
    region.opacity = scalar(TEXT("Opacity Mask"), 1.f, 4);
    auto* intensity{scalar(TEXT("Emissive Intensity"), 0.f, 5)};
    intensity->SliderMax = 0.f;
    auto* compensation{scalar(TEXT("Compensation"), 1.f, 7)};
    auto* normalise{parameter<UMaterialExpressionStaticSwitchParameter>(
        function, channel + TEXT(" Normalise Emission"), group, 6)};
    normalise->DefaultValue = true;
    normalise->A.Connect(0, compensation);
    normalise->B.Connect(0, node<UMaterialExpressionConstant>(function));
    region.intensity = intensity;
    region.compensation = normalise;
    return region;
}

void make_function(UMaterialFunction& function, UEnum& choices) {
    function.bExposeToLibrary = true;
    function.Description = TEXT("The strongest RGB mask channel selects the lit region. "
                                "Ties favour R, then G. Uncovered areas show the base surface.");
    auto* mask{node<UMaterialExpressionFunctionInput>(function)};
    mask->InputName = TEXT("Mask RGB");
    mask->InputType = FunctionInput_Vector3;
    mask->bUsePreviewValueAsDefault = true;
    mask->PreviewValue = FVector4f{0.f, 0.f, 0.f, 0.f};
    auto const palette{make_palette(function)};
    auto const r{make_region(function, TEXT("R"), 0, choices)};
    auto const g{make_region(function, TEXT("G"), 1, choices)};
    auto const b{make_region(function, TEXT("B"), 2, choices)};
    auto* base{parameter<UMaterialExpressionVectorParameter>(
        function, TEXT("Base Surface Colour"), TEXT("Base Surface"), 0)};
    base->DefaultValue = FLinearColor{0.18f, 0.18f, 0.18f, 1.f};
    auto* expression{node<UMaterialExpressionRGBPaletteMask>(function)};
    expression->MaskRGB.Connect(0, mask);
    expression->BaseSurface.Connect(0, base);
    expression->Colour1.Connect(0, palette[0]);
    expression->Colour2.Connect(0, palette[1]);
    expression->Colour3.Connect(0, palette[2]);

    auto const pack{[&](FExpressionInput& pin, Expr* Region::* member) {
        auto* rg{node<UMaterialExpressionAppendVector>(function)};
        rg->A.Connect(0, r.*member);
        rg->B.Connect(0, g.*member);
        auto* rgb{node<UMaterialExpressionAppendVector>(function)};
        rgb->A.Connect(0, rg);
        rgb->B.Connect(0, b.*member);
        pin.Connect(0, rgb);
    }};
    pack(expression->PaletteSlots, &Region::slot);
    pack(expression->Intensities, &Region::intensity);
    pack(expression->Compensations, &Region::compensation);
    pack(expression->Metallic, &Region::metallic);
    pack(expression->Roughness, &Region::roughness);
    pack(expression->Specular, &Region::specular);
    pack(expression->OpacityMask, &Region::opacity);

    auto const& outputs{expression->GetOutputs()};
    for (int32 i{}; i < outputs.Num(); ++i) {
        auto* result{node<UMaterialExpressionFunctionOutput>(function)};
        result->OutputName = outputs[i].OutputName;
        result->SortPriority = i;
        result->A.Connect(i, expression);
    }

    Library::LayoutMaterialFunctionExpressions(&function);
    Library::UpdateMaterialFunction(&function);
}

bool make_parent(UMaterial& material, UMaterialFunction& function, UTexture2D& texture) {
    material.GetEditorOnlyData()->ParameterGroupData = {
        {TEXT("Region R"), 10},
        {TEXT("Region G"), 20},
        {TEXT("Region B"), 30},
    };
    material.BlendMode = BLEND_Masked;
    material.SetShadingModel(MSM_DefaultLit);
    material.SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
    auto* mask{
        CastChecked<UMaterialExpressionTextureSampleParameter2D>(Library::CreateMaterialExpression(
            &material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -650, 0))};
    mask->ParameterName = TEXT("RGB Mask");
    mask->Group = TEXT("Mask");
    mask->Texture = &texture;
    mask->SamplerType = SAMPLERTYPE_Masks;
    auto* call{
        CastChecked<UMaterialExpressionMaterialFunctionCall>(Library::CreateMaterialExpression(
            &material, UMaterialExpressionMaterialFunctionCall::StaticClass(), -320, 0))};
    if (!call->SetMaterialFunction(&function) || call->FunctionInputs.Num() != 1) {
        return false;
    }
    call->FunctionInputs[0].Input.Connect(0, mask);
    return Library::ConnectMaterialProperty(call, TEXT("Base Colour"), MP_BaseColor) &&
           Library::ConnectMaterialProperty(call, TEXT("Emissive"), MP_EmissiveColor) &&
           Library::ConnectMaterialProperty(call, TEXT("Metallic"), MP_Metallic) &&
           Library::ConnectMaterialProperty(call, TEXT("Roughness"), MP_Roughness) &&
           Library::ConnectMaterialProperty(call, TEXT("Specular"), MP_Specular) &&
           Library::ConnectMaterialProperty(call, TEXT("Opacity Mask"), MP_OpacityMask);
}

bool compiled(UMaterialInterface& material) {
    Library::GetStatistics(&material);
    auto* resource{material.GetMaterialResource(GMaxRHIShaderPlatform)};
    if (resource && resource->GetCompileErrors().IsEmpty() &&
        resource->IsGameThreadShaderMapComplete()) {
        UE_LOG(LogTemp, Display, TEXT("Palette mask shader compiled: %s"), *material.GetPathName());
        return true;
    }
    UE_LOG(LogTemp,
           Error,
           TEXT("Palette mask shader failed: %s (%s)"),
           *material.GetPathName(),
           resource ? *FString::Join(resource->GetCompileErrors(), TEXT("\n"))
                    : TEXT("missing resource"));
    return false;
}
}

UCreatePaletteMaskCommandlet::UCreatePaletteMaskCommandlet() {
    IsEditor = true;
    IsClient = true;
    LogToConsole = true;
}

int32 UCreatePaletteMaskCommandlet::Main(FString const&) {
    using namespace ioj::palette_mask;
    for (auto name : {TEXT("E_PaletteColour"),
                      TEXT("T_PaletteMaskExample"),
                      TEXT("MF_RGBPaletteMask"),
                      TEXT("M_RGBPaletteMask"),
                      TEXT("MI_RGBPaletteExample")}) {
        if (FPackageName::DoesPackageExist(package_name(name))) {
            UE_LOG(LogTemp,
                   Error,
                   TEXT("Asset already exists: %s. Creation would replace authored edits."),
                   *package_name(name));
            return 1;
        }
    }
    auto* choices{CastChecked<UUserDefinedEnum>(FEnumEditorUtils::CreateUserDefinedEnum(
        CreatePackage(*package_name(TEXT("E_PaletteColour"))),
        TEXT("E_PaletteColour"),
        RF_Public | RF_Standalone))};
    for (int32 i{}; i < 3; ++i) {
        FEnumEditorUtils::AddNewEnumeratorForUserDefinedEnum(choices);
        if (!FEnumEditorUtils::SetEnumeratorDisplayName(
                choices, i, FText::FromString(FString::Printf(TEXT("Colour %d"), i + 1)))) {
            return 1;
        }
    }
    auto* texture{asset<UTexture2D>(TEXT("T_PaletteMaskExample"))};
    // Four solid bands give the three masks and uncovered surface a known preview on any UV mesh.
    FColor const bands[]{FColor::Black, FColor::Red, FColor::Green, FColor::Blue};
    FColor pixels[16 * 16];
    for (int32 i{}; i < UE_ARRAY_COUNT(pixels); ++i) {
        pixels[i] = bands[(i % 16) / 4];
    }
    texture->Source.Init(16, 16, 1, 1, TSF_BGRA8, reinterpret_cast<uint8 const*>(pixels));
    texture->SRGB = false;
    texture->CompressionSettings = TC_Masks;
    texture->PostEditChange();

    auto* function{asset<UMaterialFunction>(TEXT("MF_RGBPaletteMask"))};
    make_function(*function, *choices);
    auto* parent{asset<UMaterial>(TEXT("M_RGBPaletteMask"))};
    if (!make_parent(*parent, *function, *texture)) {
        UE_LOG(LogTemp, Error, TEXT("Could not connect palette mask parent graph."));
        return 1;
    }
    auto const errors{Library::RecompileMaterial(parent)};
    if (!errors.IsEmpty() || !compiled(*parent)) {
        UE_LOG(LogTemp,
               Error,
               TEXT("Could not compile palette mask parent: %s"),
               *FString::Join(errors, TEXT("\n")));
        return 1;
    }
    auto* example{asset<UMaterialInstanceConstant>(TEXT("MI_RGBPaletteExample"))};
    example->SetParentEditorOnly(parent);
    example->SetVectorParameterValueEditorOnly(TEXT("Colour 1"), FLinearColor{0.04f, 0.3f, 0.8f});
    example->SetVectorParameterValueEditorOnly(TEXT("Colour 3"), FLinearColor{0.8f, 0.25f, 0.04f});
    example->SetScalarParameterValueEditorOnly(TEXT("G Palette Colour"), 0.f);
    example->SetScalarParameterValueEditorOnly(TEXT("G Emissive Intensity"), 4.f);
    example->SetStaticSwitchParameterValueEditorOnly(TEXT("Colour 1 Use Mesh RGB"), true);
    example->SetStaticSwitchParameterValueEditorOnly(TEXT("G Normalise Emission"), true);
    Library::UpdateMaterialInstance(example);
    if (!compiled(*example)) {
        return 1;
    }
    return save(*choices) && save(*texture) && save(*function) && save(*parent) && save(*example)
             ? 0
             : 1;
}
