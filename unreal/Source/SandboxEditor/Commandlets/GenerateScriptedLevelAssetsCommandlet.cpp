#include "SandboxEditor/Commandlets/GenerateScriptedLevelAssetsCommandlet.h"

#include <Sandbox/game_flow/SpaceShipGameMode.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <Engine/Blueprint.h>
#include <Engine/World.h>
#include <FileHelpers.h>
#include <GameFramework/WorldSettings.h>
#include <Misc/PackageName.h>
#include <UObject/Package.h>
#include <UObject/SavePackage.h>
#include <UObject/UObjectGlobals.h>

namespace {
constexpr TCHAR runtime_map_package_name[]{TEXT("/SpaceGame/Levels/GameRuntime")};

auto save_asset(UObject& asset) -> bool {
    auto* const package{asset.GetOutermost()};
    package->MarkPackageDirty();
    auto const filename{FPackageName::LongPackageNameToFilename(
        package->GetName(), FPackageName::GetAssetPackageExtension())};
    FSavePackageArgs args;
    args.TopLevelFlags = RF_Public | RF_Standalone;
    args.SaveFlags = SAVE_NoError;
    if (!UPackage::SavePackage(package, &asset, *filename, args)) {
        UE_LOG(LogTemp, Error, TEXT("Could not save %s"), *filename);
        return false;
    }

    return true;
}

auto rewrite_runtime_assets() -> bool {
    auto* const config{ioj::s7_level_config::load_canonical()};
    if (!IsValid(config)) {
        UE_LOG(LogTemp, Error, TEXT("Could not load canonical runtime level config"));
        return false;
    }

    auto* const player_class{config->classes.player_ship_class.Get()};
    if (!IsValid(player_class)) {
        UE_LOG(LogTemp, Error, TEXT("Runtime level config has no player ship class"));
        return false;
    }

    auto* const blueprint{UBlueprint::GetBlueprintFromClass(player_class)};
    if (!IsValid(blueprint)) {
        UE_LOG(LogTemp, Error, TEXT("Could not find the player ship Blueprint"));
        return false;
    }

    config->Modify();
    config->player_ship_class = player_class;
    config->classes = GetDefault<ioj::USpaceGameLevelConfig>()->classes;
    return save_asset(*blueprint) && save_asset(*config);
}

auto generate_runtime_map() -> bool {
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
    return rewrite_runtime_assets() && generate_runtime_map() ? 0 : 1;
}
