#include "SandboxEditor/Commandlets/GenerateWorldSoftTargetAssetsCommandlet.h"

#include "SpaceGame/simulation/SpaceGameLevelConfig.h"

#include <Engine/StaticMesh.h>
#include <Materials/MaterialInterface.h>
#include <Misc/PackageName.h>
#include <UObject/SavePackage.h>

namespace ioj::world_soft_target_assets {
inline constexpr TCHAR material_object_path[]{
    TEXT("/SpaceGame/Generated/Materials/M_SoftTargetWorld.M_SoftTargetWorld")};
inline constexpr TCHAR mesh_object_path[]{
    TEXT("/SpaceGame/UI/InGame/WorldMarkers/SM_SoftTargetHex.SM_SoftTargetHex")};
inline constexpr TCHAR source_config_object_path[]{
    TEXT("/Game/Levels/FeatureTests/FT_soa_turrets/DA_FT_soa_entities_LevelConfig."
         "DA_FT_soa_entities_LevelConfig")};
inline constexpr TCHAR defend_capital_config_object_path[]{
    TEXT("/Game/Levels/FeatureTests/FT_soa_turrets/test_levels/DA_defend_capital_LevelConfig."
         "DA_defend_capital_LevelConfig")};
inline constexpr TCHAR batch_benchmark_config_object_path[]{TEXT(
    "/Game/Levels/FeatureTests/FT_soa_turrets/test_levels/benchmark/DA_Batch_benchmark_LevelConfig."
    "DA_Batch_benchmark_LevelConfig")};

auto save_asset(UObject& asset) -> bool {
    auto* const package{asset.GetOutermost()};
    package->MarkPackageDirty();
    auto const filename{FPackageName::LongPackageNameToFilename(
        package->GetName(), FPackageName::GetAssetPackageExtension())};
    FSavePackageArgs arguments{};
    arguments.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(package, &asset, *filename, arguments);
}

auto configure_level_config(TCHAR const* const object_path,
                            UStaticMesh& mesh,
                            UMaterialInterface& material) -> bool {
    auto* const config{LoadObject<USpaceGameLevelConfig>(nullptr, object_path)};
    if (!IsValid(config)) {
        UE_LOG(LogTemp, Error, TEXT("Could not load world soft-target config: %s"), object_path);
        return false;
    }
    config->Modify();
    config->entity_overlay.soft_target.mesh = &mesh;
    config->entity_overlay.soft_target.material = &material;
    return save_asset(*config);
}

}

UGenerateWorldSoftTargetAssetsCommandlet::UGenerateWorldSoftTargetAssetsCommandlet() {
    IsClient = true;
    IsEditor = true;
    LogToConsole = true;
}

int32 UGenerateWorldSoftTargetAssetsCommandlet::Main(FString const&) {
    using namespace ioj::world_soft_target_assets;

    auto* const material{LoadObject<UMaterialInterface>(nullptr, material_object_path)};
    if (!IsValid(material)) {
        UE_LOG(LogTemp,
               Error,
               TEXT("Could not load generated world soft-target material: %s"),
               material_object_path);
        return 1;
    }
    auto* const mesh{LoadObject<UStaticMesh>(nullptr, mesh_object_path)};
    if (!IsValid(mesh)) {
        UE_LOG(LogTemp, Error, TEXT("Could not load world soft-target mesh: %s"), mesh_object_path);
        return 1;
    }

    for (auto const* const path : {source_config_object_path,
                                   ioj::s7_level_config::canonical_object_path,
                                   defend_capital_config_object_path,
                                   batch_benchmark_config_object_path}) {
        if (!configure_level_config(path, *mesh, *material)) {
            return 1;
        }
    }

    return 0;
}
