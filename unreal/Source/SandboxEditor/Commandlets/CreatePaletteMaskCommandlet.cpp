#include "SandboxEditor/Commandlets/CreatePaletteMaskCommandlet.h"

#include <AssetRegistry/AssetRegistryModule.h>
#include <Containers/StaticArray.h>
#include <Engine/Texture2D.h>
#include <Kismet2/EnumEditorUtils.h>
#include <MaterialEditingLibrary.h>
#include <Materials/Material.h>
#include <Materials/MaterialExpressionCustom.h>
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

struct Pin {
    TCHAR const* name;
    Expr* source;
};

Expr* calculation(UMaterialFunction& function,
                  TCHAR const* title,
                  TCHAR const* code,
                  ECustomMaterialOutputType type,
                  std::initializer_list<Pin> pins) {
    auto* expr{node<UMaterialExpressionCustom>(function)};
    expr->Description = title;
    expr->Code = code;
    expr->OutputType = type;
    expr->Inputs.Reset();
    for (auto pin : pins) {
        auto& input{expr->Inputs.AddDefaulted_GetRef()};
        input.InputName = pin.name;
        input.Input.Connect(0, pin.source);
    }
    return expr;
}

struct Region {
    Expr* colour{};
    Expr* emission{};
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

Region make_region(UMaterialFunction& function,
                   FString const& channel,
                   int32 index,
                   Palette const& palette,
                   UEnum& choices) {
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
    region.colour = calculation(function,
                                TEXT("Palette colour"),
                                TEXT("return Slot < 0.5 ? First : (Slot < 1.5 ? Second : Third);"),
                                CMOT_Float3,
                                {{TEXT("Slot"), selector},
                                 {TEXT("First"), palette[0]},
                                 {TEXT("Second"), palette[1]},
                                 {TEXT("Third"), palette[2]}});
    region.metallic = scalar(TEXT("Metallic"), 0.f, 1);
    region.roughness = scalar(TEXT("Roughness"), 0.5f, 2);
    region.specular = scalar(TEXT("Specular"), 0.5f, 3);
    region.opacity = scalar(TEXT("Opacity Mask"), 1.f, 4);
    auto* intensity{scalar(TEXT("Emissive Intensity"), 0.f, 5)};
    intensity->SliderMax = 0.f;
    auto* compensation{scalar(TEXT("Compensation"), 1.f, 7)};
    auto* corrected{calculation(
        function,
        TEXT("Luminance-compensated emission"),
        TEXT("float Y = dot(Colour, float3(0.2126, 0.7152, 0.0722));\n")
            TEXT("return Colour * Intensity / pow(max(Y, 0.0001), saturate(Compensation));"),
        CMOT_Float3,
        {{TEXT("Colour"), region.colour},
         {TEXT("Intensity"), intensity},
         {TEXT("Compensation"), compensation}})};
    auto* direct{calculation(function,
                             TEXT("Emission"),
                             TEXT("return Colour * Intensity;"),
                             CMOT_Float3,
                             {{TEXT("Colour"), region.colour}, {TEXT("Intensity"), intensity}})};
    auto* normalise{parameter<UMaterialExpressionStaticSwitchParameter>(
        function, channel + TEXT(" Normalise Emission"), group, 6)};
    normalise->A.Connect(0, corrected);
    normalise->B.Connect(0, direct);
    region.emission = normalise;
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
    auto* weights{calculation(function,
                              TEXT("Region coverage"),
                              TEXT("float3 m = saturate(MaskRGB);\n")
                                  TEXT("float red = step(max(m.g, m.b), m.r);\n")
                                      TEXT("float green = (1.0 - red) * step(m.b, m.g);\n")
                                          TEXT("return m * float3(red, green, 1.0 - red - green);"),
                              CMOT_Float3,
                              {{TEXT("MaskRGB"), mask}})};
    auto const palette{make_palette(function)};
    auto const r{make_region(function, TEXT("R"), 0, palette, choices)};
    auto const g{make_region(function, TEXT("G"), 1, palette, choices)};
    auto const b{make_region(function, TEXT("B"), 2, palette, choices)};
    auto* base{parameter<UMaterialExpressionVectorParameter>(
        function, TEXT("Base Surface Colour"), TEXT("Base Surface"), 0)};
    base->DefaultValue = FLinearColor{0.18f, 0.18f, 0.18f, 1.f};
    auto const output{[&](TCHAR const* name, Expr* source, int32 order) {
        auto* result{node<UMaterialExpressionFunctionOutput>(function)};
        result->OutputName = name;
        result->SortPriority = order;
        result->A.Connect(0, source);
    }};
    auto* colour{calculation(
        function,
        TEXT("Surface colour"),
        TEXT("return Base * saturate(1.0 - W.r - W.g - W.b) + W.r * R + W.g * G + W.b * B;"),
        CMOT_Float3,
        {{TEXT("Base"), base},
         {TEXT("W"), weights},
         {TEXT("R"), r.colour},
         {TEXT("G"), g.colour},
         {TEXT("B"), b.colour}})};
    output(TEXT("Base Colour"), colour, 0);
    auto* emission{calculation(function,
                               TEXT("Masked emission"),
                               TEXT("return W.r * R + W.g * G + W.b * B;"),
                               CMOT_Float3,
                               {{TEXT("W"), weights},
                                {TEXT("R"), r.emission},
                                {TEXT("G"), g.emission},
                                {TEXT("B"), b.emission}})};
    output(TEXT("Emissive"), emission, 1);
    auto const surface{[&](TCHAR const* name, Expr* Region::* member, float neutral, int32 order) {
        auto const code{FString::Printf(
            TEXT("return dot(W, float3(R,G,B)) + %.1f * saturate(1.0 - W.r - W.g - W.b);"),
            neutral)};
        output(name,
               calculation(function,
                           name,
                           *code,
                           CMOT_Float1,
                           {{TEXT("W"), weights},
                            {TEXT("R"), r.*member},
                            {TEXT("G"), g.*member},
                            {TEXT("B"), b.*member}}),
               order);
    }};
    surface(TEXT("Metallic"), &Region::metallic, 0.f, 2);
    surface(TEXT("Roughness"), &Region::roughness, 0.5f, 3);
    surface(TEXT("Specular"), &Region::specular, 0.5f, 4);
    surface(TEXT("Opacity Mask"), &Region::opacity, 1.f, 5);
    Library::LayoutMaterialFunctionExpressions(&function);
    Library::UpdateMaterialFunction(&function);
}

bool make_parent(UMaterial& material, UMaterialFunction& function, UTexture2D& texture) {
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
