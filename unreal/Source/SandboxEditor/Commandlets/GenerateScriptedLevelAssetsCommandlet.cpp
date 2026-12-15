#include "SandboxEditor/Commandlets/GenerateScriptedLevelAssetsCommandlet.h"

#include <Sandbox/game_flow/SpaceShipGameMode.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGame/simulation/TestBatchOrchestrator.h>

#include <SandboxShaders/GpuStarfield/GpuStarfieldActor.h>

#include <AssetRegistry/AssetRegistryModule.h>
#include <Engine/World.h>
#include <FileHelpers.h>
#include <GameFramework/WorldSettings.h>
#include <Misc/PackageName.h>
#include <UObject/Package.h>
#include <UObject/SavePackage.h>
#include <UObject/UnrealType.h>

namespace {
auto constexpr& runtime_config_package_name{ioj::s7_level_config::canonical_package_name};
auto constexpr& runtime_config_asset_name{ioj::s7_level_config::canonical_asset_name};
constexpr TCHAR scripted_level_source_config_object_path[]{
    TEXT("/Game/Levels/FeatureTests/FT_soa_turrets/DA_FT_soa_entities_LevelConfig."
         "DA_FT_soa_entities_LevelConfig")};
constexpr TCHAR runtime_map_package_name[]{TEXT("/SpaceGame/Levels/GameRuntime")};

auto save_asset(UObject& asset) -> bool {
    auto* const package{asset.GetOutermost()};
    package->MarkPackageDirty();
    auto const filename{FPackageName::LongPackageNameToFilename(
        package->GetName(), FPackageName::GetAssetPackageExtension())};
    FSavePackageArgs args;
    args.TopLevelFlags = RF_Public | RF_Standalone;
    args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(package, &asset, *filename, args);
}

auto load_or_create_runtime_config() -> ioj::USpaceGameLevelConfig* {
    auto const object_path{
        FString::Printf(TEXT("%s.%s"), runtime_config_package_name, runtime_config_asset_name)};
    auto* const source{
        LoadObject<ioj::USpaceGameLevelConfig>(nullptr, scripted_level_source_config_object_path)};
    if (!IsValid(source)) {
        UE_LOG(LogTemp, Error, TEXT("Could not load source level config"));
        return nullptr;
    }

    auto* config{LoadObject<ioj::USpaceGameLevelConfig>(nullptr, *object_path)};
    if (!IsValid(config)) {
        auto* const package{CreatePackage(runtime_config_package_name)};
        config = Cast<ioj::USpaceGameLevelConfig>(StaticDuplicateObject(
            source, package, runtime_config_asset_name, RF_Public | RF_Standalone));
        if (!IsValid(config)) {
            UE_LOG(LogTemp, Error, TEXT("Could not duplicate runtime level config"));
            return nullptr;
        }

        FAssetRegistryModule::AssetCreated(config);
    }

    config->Modify();
    for (TFieldIterator<FProperty> property{ioj::USpaceGameLevelConfig::StaticClass(),
                                            EFieldIteratorFlags::ExcludeSuper};
         property;
         ++property) {
        property->CopyCompleteValue_InContainer(config, source);
    }
    return save_asset(*config) ? config : nullptr;
}

auto generate_runtime_map() -> bool {
    auto* const config{load_or_create_runtime_config()};
    if (!IsValid(config)) {
        return false;
    }

    auto* const world{UEditorLoadingAndSavingUtils::NewBlankMap(false)};
    if (!IsValid(world)) {
        UE_LOG(LogTemp, Error, TEXT("Could not create blank runtime map"));
        return false;
    }

    auto* const world_settings{world->GetWorldSettings()};
    if (!IsValid(world_settings)) {
        UE_LOG(LogTemp, Error, TEXT("Could not configure the runtime game mode"));
        return false;
    }

    world_settings->DefaultGameMode = ioj::ASpaceShipGameMode::StaticClass();

    auto* const orchestrator{world->SpawnActor<ioj::ATestBatchOrchestrator>()};
    if (!IsValid(orchestrator)) {
        UE_LOG(LogTemp, Error, TEXT("Could not spawn runtime orchestrator"));
        return false;
    }
    orchestrator->set_level_config(*config);

    auto* const starfield{world->SpawnActor<ioj::AGpuStarfieldActor>()};
    if (!IsValid(starfield)) {
        UE_LOG(LogTemp, Error, TEXT("Could not spawn runtime GPU starfield"));
        return false;
    }

    auto const filename{FPackageName::LongPackageNameToFilename(
        runtime_map_package_name, FPackageName::GetMapPackageExtension())};
    return FEditorFileUtils::SaveLevel(world->PersistentLevel, filename);
}

}

UGenerateScriptedLevelAssetsCommandlet::UGenerateScriptedLevelAssetsCommandlet() {
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
}

int32 UGenerateScriptedLevelAssetsCommandlet::Main(FString const&) {
    return generate_runtime_map() ? 0 : 1;
}
