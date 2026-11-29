#include "PackageTools.h"
#include "SandboxEditor/material/MaterialEmitter.h"
#include <ioj/expected.h>

#include <lispb/indices.h>
#include <material_gen/BlendMode.h>
#include <material_gen/CompiledMaterial.h>
#include <material_gen/MaterialDomain.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/SourceHash.h>
#include <SandboxCoreEngine/strings.h>

#include "Algo/Count.h"
#include "CQTest.h"
#include "Engine/Texture.h"
#include "HAL/FileManager.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string>

namespace {

auto material_text(material_synth::MaterialIR const& material, lispb::StringId const id)
    -> FString {
    auto const value{material.text(id)};
    FUTF8ToTCHAR const converted{value.data(), static_cast<int32>(value.size())};
    return FString{converted.Length(), converted.Get()};
}

auto load_compiled(TCHAR const* const filename, FString const& package_directory)
    -> material_synth::MaterialResult<material_synth::CompiledMaterial> {
    auto const path{FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir(),
                                                      FString{TEXT("MaterialGen/")} + filename)};
    TArray<uint8> bytes;
    if (!FFileHelper::LoadFileToArray(bytes, *path)) {
        return ioj::err<material_synth::MaterialResult<material_synth::CompiledMaterial>>(
            "unable to load compiled golden material");
    }
    auto compiled{material_synth::deserialize(
        std::span{bytes.GetData(), static_cast<std::size_t>(bytes.Num())})};
    if (compiled) {
        auto& ir{compiled->material};
        auto const name{material_text(ir, ir.settings.name)};
        auto const package_path{FPaths::Combine(package_directory, name)};
        ir.settings.package_path = ir.intern(ioj::to_string(package_path));
        if (ir.settings.flags.adopt_existing()) {
            NewObject<UMaterial>(
                CreatePackage(*package_path), FName{*name}, RF_Public | RF_Standalone);
        }
    }
    return compiled;
}

auto topology(UMaterial const& material) -> TArray<FString> {
    TArray<FString> result;
    for (auto const expression : material.GetExpressions()) {
        result.Add(expression->GetClass()->GetPathName());
    }
    return result;
}

auto package_bytes(UMaterial const& material) -> TArray<uint8> {
    auto const filename{FPackageName::LongPackageNameToFilename(
        material.GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension())};
    TArray<uint8> bytes;
    FFileHelper::LoadFileToArray(bytes, *filename);
    return bytes;
}

}

TEST_CLASS(MaterialSynth, "SandboxEditor.MaterialSynth")
{
    FString package_directory{
        FPaths::Combine(TEXT("/Game/Generated/Materials/Automation"), FGuid::NewGuid().ToString())};

    AFTER_EACH()
    {
        auto const directory{FPackageName::LongPackageNameToFilename(package_directory)};
        TestRunner->TestTrue(TEXT("Temporary material packages are removed"),
                             IFileManager::Get().DeleteDirectory(*directory, false, true));
    }

    TEST_METHOD(GeneratesCompilesSavesReloadsAndIsIdempotent)
    {
        auto const compiled{load_compiled(TEXT("UiGlowComposite.smat"), package_directory)};
        if (!TestRunner->TestTrue(TEXT("Compiled golden material loads"), compiled.has_value())) {
            return;
        }

        auto const source_path{material_text(compiled->material, compiled->source_path)};
        auto const source_hash{material_text(compiled->material, compiled->source_hash)};
        auto const first{material_synth::emit(compiled->material, source_path, source_hash)};
        if (!TestRunner->TestTrue(TEXT("First generation succeeds"),
                                  first.material != nullptr && first.errors.IsEmpty())) {
            return;
        }
        auto const first_topology{topology(*first.material)};

        TestRunner->TestEqual(TEXT("Material domain is UI"), first.material->MaterialDomain, MD_UI);
        TestRunner->TestEqual(
            TEXT("Blend mode is additive"), first.material->BlendMode, BLEND_Additive);
        TestRunner->TestEqual(TEXT("Thirteen expressions are emitted"), first_topology.Num(), 13);

        int32 parameter_count{};
        int32 sample_count{};
        int32 mask_count{};
        UMaterialExpressionCustom const* custom{};
        for (auto const expression : first.material->GetExpressions()) {
            if (expression->IsA<UMaterialExpressionScalarParameter>() ||
                expression->IsA<UMaterialExpressionVectorParameter>() ||
                expression->IsA<UMaterialExpressionTextureObjectParameter>()) {
                ++parameter_count;
            }
            sample_count +=
                expression->GetClass() == UMaterialExpressionTextureSample::StaticClass() ? 1 : 0;
            mask_count += expression->IsA<UMaterialExpressionComponentMask>() ? 1 : 0;
            if (auto const* candidate{Cast<UMaterialExpressionCustom>(expression)}) {
                custom = candidate;
            }
        }
        TestRunner->TestEqual(TEXT("Four parameters are emitted"), parameter_count, 4);
        TestRunner->TestEqual(TEXT("Texture sampling uses two native nodes"), sample_count, 2);
        TestRunner->TestEqual(TEXT("Channel selection uses three native nodes"), mask_count, 3);
        if (TestRunner->TestNotNull(TEXT("Custom expression is emitted"), custom)) {
            TestRunner->TestEqual(
                TEXT("Only the conditional mask remains opaque"), custom->Inputs.Num(), 2);
            if (custom->Inputs.Num() == 2) {
                TestRunner->TestEqual(TEXT("Custom input order starts with Preserve"),
                                      custom->Inputs[0].InputName,
                                      FName{TEXT("Preserve")});
                TestRunner->TestEqual(TEXT("Custom input order ends with CoreAlpha"),
                                      custom->Inputs[1].InputName,
                                      FName{TEXT("CoreAlpha")});
            }
        }
        auto const* emissive{first.material->GetExpressionInputForProperty(MP_EmissiveColor)};
        TestRunner->TestTrue(TEXT("Emissive ends at native arithmetic"),
                             emissive != nullptr &&
                                 emissive->Expression->IsA<UMaterialExpressionMultiply>());
        auto& metadata{first.material->GetOutermost()->GetMetaData()};
        TestRunner->TestEqual(
            TEXT("Ownership metadata is recorded"),
            FString{metadata.GetValue(first.material, material_synth::ownership_key)},
            FString{material_synth::generator_owner});
        TestRunner->TestEqual(
            TEXT("Source metadata is recorded"),
            FString{metadata.GetValue(first.material, material_synth::source_key)},
            source_path);
        TestRunner->TestEqual(
            TEXT("Source hash metadata is recorded"),
            FString{metadata.GetValue(first.material, material_synth::source_hash_key)},
            source_hash);
        TestRunner->TestEqual(
            TEXT("Generator version metadata is recorded"),
            FString{metadata.GetValue(first.material, material_synth::version_key)},
            FString{material_synth::generator_version});

        auto const first_bytes{package_bytes(*first.material)};
        TestRunner->TestTrue(TEXT("First generation writes the package"),
                             first.changed && !first_bytes.IsEmpty());
        auto const second{material_synth::emit(compiled->material, source_path, source_hash)};
        if (TestRunner->TestTrue(TEXT("Second generation succeeds"),
                                 second.material != nullptr && second.errors.IsEmpty())) {
            TestRunner->TestFalse(TEXT("Matching material generation does not save"),
                                  second.changed);
            TestRunner->TestTrue(TEXT("Regeneration preserves structural topology"),
                                 topology(*second.material) == first_topology);
            TestRunner->TestTrue(TEXT("Matching material generation preserves package bytes"),
                                 package_bytes(*second.material) == first_bytes);
        }

        auto const package_path{
            material_text(compiled->material, compiled->material.settings.package_path)};
        FText unload_error;
        if (!UPackageTools::UnloadPackages({first.material->GetOutermost()}, unload_error)) {
            TestRunner->AddError(unload_error.ToString());
            return;
        }
        auto* const loaded_package{LoadPackage(nullptr, *package_path, LOAD_None)};
        auto* const reloaded{loaded_package != nullptr
                                 ? FindObject<UMaterial>(loaded_package, TEXT("M_UiGlowComposite"))
                                 : nullptr};
        TestRunner->TestNotNull(TEXT("Saved material reloads from its package"), reloaded);
        if (loaded_package) {
            ResetLoaders(loaded_package);
        }
    }

    TEST_METHOD(GeneratesAdoptedNativeAndHybridMaterials)
    {
        auto const glowing_cross{load_compiled(TEXT("GlowingCross.smat"), package_directory)};
        auto const energy_shield{load_compiled(TEXT("EnergyShield.smat"), package_directory)};
        if (!TestRunner->TestTrue(TEXT("Migrated artifacts load"),
                                  glowing_cross.has_value() && energy_shield.has_value())) {
            return;
        }

        auto const emit_compiled{[](material_synth::CompiledMaterial const& compiled) {
            return material_synth::emit(compiled.material,
                                        material_text(compiled.material, compiled.source_path),
                                        material_text(compiled.material, compiled.source_hash));
        }};
        auto const native_result{emit_compiled(*glowing_cross)};
        auto const hybrid_result{emit_compiled(*energy_shield)};
        if (!TestRunner->TestTrue(
                TEXT("Native and hybrid material generation succeeds"),
                native_result.material != nullptr && native_result.errors.IsEmpty() &&
                    hybrid_result.material != nullptr && hybrid_result.errors.IsEmpty())) {
            return;
        }

        auto const count_expressions{[](UMaterial const& material, UClass const* const type) {
            return Algo::CountIf(material.GetExpressions(), [type](auto const expression) {
                return expression->GetClass() == type;
            });
        }};
        TestRunner->TestEqual(
            TEXT("Glowing Cross has no opaque shader expression"),
            count_expressions(*native_result.material, UMaterialExpressionCustom::StaticClass()),
            SIZE_T{0});
        TestRunner->TestEqual(TEXT("Glowing Cross samples its icon natively"),
                              count_expressions(*native_result.material,
                                                UMaterialExpressionTextureSample::StaticClass()),
                              SIZE_T{1});
        auto const* native_emissive{
            native_result.material->GetExpressionInputForProperty(MP_EmissiveColor)};
        auto const* native_base_color{
            native_result.material->GetExpressionInputForProperty(MP_BaseColor)};
        TestRunner->TestTrue(TEXT("Glowing Cross emissive ends at native arithmetic"),
                             native_emissive != nullptr &&
                                 native_emissive->Expression->IsA<UMaterialExpressionMultiply>());
        TestRunner->TestTrue(TEXT("Glowing Cross base colour is connected"),
                             native_base_color != nullptr &&
                                 native_base_color->Expression != nullptr);

        TestRunner->TestEqual(
            TEXT("Energy Shield retains one shader-function leaf"),
            count_expressions(*hybrid_result.material, UMaterialExpressionCustom::StaticClass()),
            SIZE_T{1});
        TestRunner->TestEqual(
            TEXT("Energy Shield performs world-relative subtraction natively"),
            count_expressions(*hybrid_result.material, UMaterialExpressionSubtract::StaticClass()),
            SIZE_T{1});
        TestRunner->TestTrue(TEXT("Energy Shield extracts shader outputs with native masks"),
                             count_expressions(*hybrid_result.material,
                                               UMaterialExpressionComponentMask::StaticClass()) >=
                                 4);
        auto const* hybrid_opacity{
            hybrid_result.material->GetExpressionInputForProperty(MP_Opacity)};
        TestRunner->TestTrue(
            TEXT("Energy Shield opacity is connected"),
            hybrid_opacity != nullptr &&
                hybrid_opacity->Expression->IsA<UMaterialExpressionComponentMask>());
    }

    TEST_METHOD(GeneratesWorldSurfaceMaterialWithPerInstanceRangeData)
    {
        auto const compiled{load_compiled(TEXT("SoftTargetWorld.smat"), package_directory)};
        if (!TestRunner->TestTrue(TEXT("Compiled world material loads"), compiled.has_value())) {
            return;
        }

        auto const source_path{material_text(compiled->material, compiled->source_path)};
        auto const source_hash{material_text(compiled->material, compiled->source_hash)};
        auto const emitted{material_synth::emit(compiled->material, source_path, source_hash)};
        if (!TestRunner->TestTrue(TEXT("World material generation succeeds"),
                                  emitted.material != nullptr && emitted.errors.IsEmpty())) {
            for (auto const& error : emitted.errors) {
                TestRunner->AddError(error);
            }
            return;
        }

        auto& material{*emitted.material};
        TestRunner->TestEqual(
            TEXT("Material domain is surface"), material.MaterialDomain, MD_Surface);
        TestRunner->TestEqual(
            TEXT("Blend mode is translucent"), material.BlendMode, BLEND_Translucent);
        TestRunner->TestTrue(TEXT("Material is unlit"),
                             material.GetShadingModels().HasShadingModel(MSM_Unlit));
        TestRunner->TestTrue(TEXT("Material is two-sided"), material.TwoSided);
        TestRunner->TestTrue(TEXT("Material disables depth testing"), material.bDisableDepthTest);
        TestRunner->TestTrue(TEXT("Material supports instanced static meshes"),
                             material.GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));

        TArray<int32> custom_data_indices;
        int32 append_count{};
        int32 lerp_count{};
        int32 multiply_count{};
        int32 saturate_count{};
        int32 custom_count{};
        int32 if_count{};
        for (auto const expression : material.GetExpressions()) {
            if (auto const* custom_data{
                    Cast<UMaterialExpressionPerInstanceCustomData>(expression)}) {
                custom_data_indices.Add(custom_data->DataIndex);
            }
            append_count += expression->IsA<UMaterialExpressionAppendVector>() ? 1 : 0;
            lerp_count += expression->IsA<UMaterialExpressionLinearInterpolate>() ? 1 : 0;
            multiply_count += expression->IsA<UMaterialExpressionMultiply>() ? 1 : 0;
            saturate_count += expression->IsA<UMaterialExpressionSaturate>() ? 1 : 0;
            custom_count += expression->IsA<UMaterialExpressionCustom>() ? 1 : 0;
            if_count += expression->IsA<UMaterialExpressionIf>() ? 1 : 0;
        }
        custom_data_indices.Sort();
        static_cast<void>(
            Assert.AreEqual(TArray<int32>{0, 1, 2, 3, 4, 5},
                            custom_data_indices,
                            TEXT("Six contiguous per-instance data indices are emitted")));
        TestRunner->TestEqual(
            TEXT("RGB construction remains inside the procedural emissive node"), append_count, 0);
        TestRunner->TestEqual(TEXT("Range intensity emits four Lerp nodes"), lerp_count, 4);
        TestRunner->TestEqual(
            TEXT("Range and surface shaping emit eight Multiply nodes"), multiply_count, 8);
        TestRunner->TestEqual(TEXT("Range and pulse emit two Saturate nodes"), saturate_count, 2);
        TestRunner->TestEqual(
            TEXT("World material retains two procedural Custom nodes"), custom_count, 2);
        TestRunner->TestEqual(TEXT("Range lock emits one native If node"), if_count, 1);

        auto const* emissive{material.GetExpressionInputForProperty(MP_EmissiveColor)};
        auto const* opacity{material.GetExpressionInputForProperty(MP_Opacity)};
        TestRunner->TestTrue(TEXT("Emissive output is connected"),
                             emissive != nullptr && emissive->Expression != nullptr);
        TestRunner->TestTrue(TEXT("Emissive output remains the procedural texture-flow node"),
                             emissive != nullptr &&
                                 emissive->Expression->IsA<UMaterialExpressionCustom>());
        TestRunner->TestTrue(TEXT("Opacity output is connected"),
                             opacity != nullptr && opacity->Expression != nullptr);
    }
};
